#pragma once
#include "../audio/audio.hpp"
#include "../tools/config.hpp"
#include "../tools/tools.hpp"
#include "playlist_overlayer_page.hpp"
#include <ftxui/ftxui.hpp>
#include <bits/stdc++.h>

using namespace std;
using namespace ftxui;

class ViewPagePlaylist {
private:
  static constexpr int kSidebarWidth = 32;
  static constexpr int kDetailWidth = 32;
  static constexpr int kFallbackSongTextWidth = 24;
  // 与播放页的滚动槽位错开，避免切换焦点时继承其他列表的滚动进度
  static constexpr size_t kSidebarScrollSlot = 100000;
  static constexpr size_t kSongScrollSlot = 200000;
  static constexpr size_t kHeaderScrollSlot = 300000;

  struct CategoryData {
    vector<string> names;
    vector<vector<PlayLists::Song>> songs;
  };

  Audio &audio_;
  Config &config_;
  PlayLists &playlists_;
  function<void()> on_play_;
  function<void()> on_quit_;

  array<CategoryData, 3> categories_;
  vector<string> category_entries_ = {"歌单", "专辑", "艺术家"};
  vector<string> sidebar_entries_;
  vector<string> song_entries_;
  vector<PlayLists::Song> songs_;
  unordered_set<uint> selected_song_ids_;

  int category_index_ = 0;
  int sidebar_selected_ = 0;
  int song_selected_ = 0;
  int loaded_category_ = -1;
  int loaded_sidebar_ = -1;

  string search_text_;
  bool search_active_ = false;

  Box songs_panel_box_{};
  string detail_path_;
  uint detail_duration_ms_ = 0;
  size_t detail_lyric_lines_ = 0;

  Component category_menu_;
  Component sidebar_menu_;
  Component song_menu_;
  Component top_bar_;
  Component sidebar_;
  Component songs_panel_;
  Component details_;
  Component root_;
  Box add_playlist_entry_box_{};
  ViewPagePlaylistOverlayer overlayer_;

  void loadData() {
    // 歌单分类：按歌单表顺序列出歌单及其中的歌曲
    categories_[0] = {};
    for (const auto &playlist : playlists_.getPlaylistTable()) {
      const string name = playlist.name.empty() ? "未命名歌单" : playlist.name;
      categories_[0].names.push_back(name);
      categories_[0].songs.push_back(playlists_.getSongsInPlaylist(playlist.id));
    }

    // 专辑 / 艺术家分类：从全部歌曲中按元数据分组
    const vector<PlayLists::Song> all_songs = playlists_.getAllSongs();
    auto group_songs = [&](CategoryData &data, const string &fallback,
                           const function<string(const PlayLists::Song &)> &key_of) {
      data = {};
      unordered_map<string, size_t> order;
      for (const auto &song : all_songs) {
        string key = key_of(song);
        if (key.empty()) {
          key = fallback;
        }
        auto it = order.find(key);
        size_t index = 0;
        if (it == order.end()) {
          index = data.names.size();
          order.emplace(key, index);
          data.names.push_back(key);
          data.songs.emplace_back();
        } else {
          index = it->second;
        }
        data.songs[index].push_back(song);
      }
    };
    group_songs(categories_[1], "未知专辑",
                [](const PlayLists::Song &song) { return song.album; });
    group_songs(categories_[2], "未知艺术家",
                [](const PlayLists::Song &song) { return song.artist; });
  }

  void clearSongs() {
    loaded_sidebar_ = -1;
    setSongSelected(-1);
    songs_.clear();
    song_entries_.clear();
  }

  void setSongSelected(int index) {
    song_selected_ = index;
  }

  bool isSearching() const { return !search_text_.empty(); }

  bool isAddPlaylistEntry(int index) const {
    return category_index_ == 0 && !sidebar_entries_.empty() &&
           index == static_cast<int>(sidebar_entries_.size()) - 1;
  }

  void loadSidebarEntries() {
    sidebar_entries_ = categories_[loaded_category_].names;
    if (loaded_category_ == 0) {
      sidebar_entries_.push_back("添加歌单");
    }
  }

  static void popUtf8Char(string &text) {
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) {
      text.pop_back();
    }
    if (!text.empty()) {
      text.pop_back();
    }
  }

  void rebuildSongs() {
    if (!search_text_.empty()) {
      loaded_sidebar_ = sidebar_selected_;
      songs_ = playlists_.searchSongs(search_text_);
    } else {
      if (loaded_category_ < 0 || loaded_category_ >= static_cast<int>(categories_.size()) ||
          sidebar_selected_ < 0 ||
          sidebar_selected_ >= static_cast<int>(sidebar_entries_.size())) {
        clearSongs();
        return;
      }

      const auto &groups = categories_[loaded_category_].songs;
      if (sidebar_selected_ >= static_cast<int>(groups.size())) {
        clearSongs();
        return;
      }

      loaded_sidebar_ = sidebar_selected_;
      songs_ = groups[sidebar_selected_];
    }
    song_entries_.clear();
    song_entries_.reserve(songs_.size());
    for (const auto &song : songs_) {
      string label = song.title.empty()
                         ? fs::path(song.file_path).filename().string()
                         : song.title;
      if (!song.artist.empty()) {
        label += " - " + song.artist;
      }
      song_entries_.push_back(std::move(label));
    }
    if (song_entries_.empty()) {
      setSongSelected(-1);
    } else {
      setSongSelected(std::clamp(song_selected_, 0,
                                 static_cast<int>(song_entries_.size()) - 1));
    }
  }

  // 将菜单的选择同步到当前分类 / 子类 / 歌曲列表
  void syncData() {
    if (category_index_ < 0 || category_index_ >= static_cast<int>(categories_.size())) {
      category_index_ = 0;
    }

    if (category_index_ != loaded_category_) {
      loaded_category_ = category_index_;
      loadSidebarEntries();
      setSongSelected(0);
      if (sidebar_entries_.empty()) {
        sidebar_selected_ = -1;
        clearSongs();
      } else {
        sidebar_selected_ = 0;
        rebuildSongs();
      }
      return;
    }

    if (sidebar_entries_.empty()) {
      sidebar_selected_ = -1;
      if (loaded_sidebar_ != -1) {
        clearSongs();
      }
      return;
    }

    sidebar_selected_ =
        std::clamp(sidebar_selected_, 0, static_cast<int>(sidebar_entries_.size()) - 1);
    if (isAddPlaylistEntry(sidebar_selected_)) {
      return;
    }
    if (sidebar_selected_ != loaded_sidebar_) {
      setSongSelected(0);
      rebuildSongs();
    } else if (song_entries_.empty()) {
      if (song_selected_ != -1) {
        setSongSelected(-1);
      }
    } else {
      const int clamped =
          std::clamp(song_selected_, 0, static_cast<int>(song_entries_.size()) - 1);
      if (clamped != song_selected_) {
        setSongSelected(clamped);
      }
    }
  }

  string currentGroupName() const {
    int index = sidebar_selected_;
    if (isAddPlaylistEntry(index)) {
      index = loaded_sidebar_;
    }
    if (sidebar_entries_.empty() || index < 0 ||
        index >= static_cast<int>(sidebar_entries_.size())) {
      return "";
    }
    return sidebar_entries_[index];
  }

  const PlayLists::Song *selectedSong() const {
    if (songs_.empty() || song_selected_ < 0 ||
        song_selected_ >= static_cast<int>(songs_.size())) {
      return nullptr;
    }
    return &songs_[song_selected_];
  }

  uint currentPlaylistId() {
    if (loaded_category_ != 0 || loaded_sidebar_ < 0) {
      return 0;
    }
    const auto tables = playlists_.getPlaylistTable();
    if (loaded_sidebar_ >= static_cast<int>(tables.size())) {
      return 0;
    }
    return tables[loaded_sidebar_].id;
  }

  // 浮动页执行增删改后重新加载分类和当前歌曲列表，并保留当前分组。
  void refreshAfterOverlay() {
    const string group_name = currentGroupName();
    const int old_sidebar = sidebar_selected_;
    loadData();
    category_index_ = std::clamp(
        category_index_, 0, static_cast<int>(categories_.size()) - 1);
    loaded_category_ = category_index_;
    loadSidebarEntries();
    int next_sidebar = -1;
    if (!sidebar_entries_.empty()) {
      if (!group_name.empty()) {
        auto it = std::find(sidebar_entries_.begin(), sidebar_entries_.end(),
                            group_name);
        if (it != sidebar_entries_.end()) {
          next_sidebar = static_cast<int>(it - sidebar_entries_.begin());
        }
      }
      if (next_sidebar < 0) {
        next_sidebar = std::clamp(
            old_sidebar, 0, static_cast<int>(sidebar_entries_.size()) - 1);
      }
    }
    sidebar_selected_ = next_sidebar;
    loaded_sidebar_ = -1;
    selected_song_ids_.clear();
    rebuildSongs();
    syncData();
  }

  bool openOverlay() {
    vector<PlayLists::Song> selected;
    selected.reserve(selected_song_ids_.size());
    for (const auto &song : songs_) {
      if (selected_song_ids_.count(song.id) > 0) {
        selected.push_back(song);
      }
    }
    if (selected.empty()) {
      return false;
    }

    uint playlist_id = 0;
    string playlist_name;
    if (loaded_category_ == 0 && !isSearching()) {
      playlist_id = currentPlaylistId();
      playlist_name = currentGroupName();
    }
    overlayer_.open(selected, playlist_id, playlist_name);
    return true;
  }

  // 新建歌单后刷新侧栏并选中新歌单。
  void refreshAfterPlaylistAdded(uint playlist_id) {
    loadData();
    category_index_ = 0;
    loaded_category_ = 0;
    loadSidebarEntries();
    int next_sidebar = 0;
    const auto tables = playlists_.getPlaylistTable();
    for (int i = 0; i < static_cast<int>(tables.size()); ++i) {
      if (tables[i].id == playlist_id) {
        next_sidebar = i;
        break;
      }
    }
    if (sidebar_entries_.empty()) {
      sidebar_selected_ = -1;
    } else {
      sidebar_selected_ = std::clamp(
          next_sidebar, 0, static_cast<int>(sidebar_entries_.size()) - 1);
    }
    loaded_sidebar_ = -1;
    selected_song_ids_.clear();
    rebuildSongs();
    syncData();
  }

  void movePlaylistSongs(int direction) {
    if (loaded_category_ != 0 || isSearching() || songs_.empty() ||
        songs_.size() != song_entries_.size() || song_selected_ < 0 ||
        song_selected_ >= static_cast<int>(songs_.size())) {
      return;
    }

    const uint playlist_id = currentPlaylistId();
    if (playlist_id == 0 || loaded_sidebar_ >= static_cast<int>(categories_[0].songs.size())) {
      return;
    }

    const uint focused_id = songs_[song_selected_].id;
    bool has_selected = false;
    for (const auto &song : songs_) {
      if (selected_song_ids_.count(song.id) > 0) {
        has_selected = true;
        break;
      }
    }
    auto should_move = [&](const PlayLists::Song &song) {
      return has_selected ? selected_song_ids_.count(song.id) > 0 : song.id == focused_id;
    };

    vector<PlayLists::Song> new_songs = songs_;
    vector<string> new_entries = song_entries_;
    bool changed = false;
    auto swap_songs = [&](size_t a, size_t b) {
      std::swap(new_songs[a], new_songs[b]);
      std::swap(new_entries[a], new_entries[b]);
      changed = true;
    };

    if (direction < 0) {
      for (size_t i = 1; i < new_songs.size(); ++i) {
        if (should_move(new_songs[i]) && !should_move(new_songs[i - 1])) {
          swap_songs(i, i - 1);
        }
      }
    } else {
      for (size_t i = new_songs.size() - 1; i > 0; --i) {
        if (should_move(new_songs[i - 1]) && !should_move(new_songs[i])) {
          swap_songs(i - 1, i);
        }
      }
    }

    if (!changed) {
      return;
    }

    vector<uint> song_ids;
    song_ids.reserve(new_songs.size());
    for (const auto &song : new_songs) {
      song_ids.push_back(song.id);
    }
    if (!playlists_.updatePlaylistOrder(playlist_id, song_ids)) {
      return;
    }

    songs_ = std::move(new_songs);
    song_entries_ = std::move(new_entries);
    categories_[0].songs[loaded_sidebar_] = songs_;

    int new_focus = 0;
    for (size_t i = 0; i < songs_.size(); ++i) {
      if (songs_[i].id == focused_id) {
        new_focus = static_cast<int>(i);
        break;
      }
    }
    while (song_selected_ < new_focus) {
      song_menu_->OnEvent(Event::ArrowDown);
    }
    while (song_selected_ > new_focus) {
      song_menu_->OnEvent(Event::ArrowUp);
    }
  }

  int songListTextWidth() const {
    const int panel_width = songs_panel_box_.x_max - songs_panel_box_.x_min + 1;
    if (panel_width <= 1) {
      return kFallbackSongTextWidth;
    }
    return std::max(1, panel_width - 2);
  }

  static string formatDuration(uint duration_ms) {
    if (duration_ms == 0) {
      return "未知";
    }
    const uint total_seconds = duration_ms / 1000;
    const uint hours = total_seconds / 3600;
    const uint minutes = (total_seconds % 3600) / 60;
    const uint seconds = total_seconds % 60;
    ostringstream out;
    if (hours > 0) {
      out << hours << ':' << setw(2) << setfill('0') << minutes;
    } else {
      out << minutes;
    }
    out << ':' << setw(2) << setfill('0') << seconds;
    return out.str();
  }

  // 按显示宽度切分普通文本（保留显式换行，必要时按字形硬断）
  static vector<string> wrapDisplayText(const string &content, int max_width) {
    max_width = std::max(1, max_width);
    vector<string> result;
    size_t paragraph_begin = 0;
    while (true) {
      const size_t paragraph_end = content.find('\n', paragraph_begin);
      const string paragraph =
          content.substr(paragraph_begin, paragraph_end == string::npos
                                               ? string::npos
                                               : paragraph_end - paragraph_begin);

      vector<string> glyphs;
      vector<int> widths;
      for (auto &glyph : Utf8ToGlyphs(paragraph)) {
        const int width = string_width(glyph);
        if (width == 0) {
          continue;
        }
        glyphs.push_back(std::move(glyph));
        widths.push_back(width);
      }

      if (glyphs.empty()) {
        result.emplace_back();
      } else {
        size_t line_begin = 0;
        while (line_begin < glyphs.size()) {
          int used_width = 0;
          size_t index = line_begin;
          while (index < glyphs.size()) {
            if (index > line_begin && used_width + widths[index] > max_width) {
              break;
            }
            used_width += widths[index];
            ++index;
          }
          size_t line_end = index;
          while (line_end > line_begin && glyphs[line_end - 1] == " ") {
            --line_end;
          }
          string row;
          for (size_t i = line_begin; i < line_end; ++i) {
            row += glyphs[i];
          }
          result.push_back(std::move(row));
          line_begin = index;
          while (line_begin < glyphs.size() && glyphs[line_begin] == " ") {
            ++line_begin;
          }
        }
      }

      if (paragraph_end == string::npos) {
        break;
      }
      paragraph_begin = paragraph_end + 1;
      if (paragraph_begin == content.size()) {
        result.emplace_back();
        break;
      }
    }
    if (result.empty()) {
      result.emplace_back();
    }
    return result;
  }

  Element makeWrappedTitle(const string &content, int width) const {
    Elements rows;
    for (const auto &line : wrapDisplayText(content, width)) {
      rows.push_back(text(line) | bold | color(config_.color_scheme));
    }
    return vbox(std::move(rows));
  }

  Element makeInfoRow(const string &label, const string &value, int width) const {
    const string prefix = label + "：";
    const int prefix_width = string_width(prefix);
    const int value_width = std::max(1, width - prefix_width);
    const vector<string> lines = wrapDisplayText(value, value_width);
    const string indent(static_cast<size_t>(std::max(0, prefix_width)), ' ');
    Elements rows;
    for (size_t i = 0; i < lines.size(); ++i) {
      if (i == 0) {
        rows.push_back(hbox({text(prefix) | dim, text(lines[i])}));
      } else {
        rows.push_back(hbox({text(indent), text(lines[i])}));
      }
    }
    return vbox(std::move(rows));
  }

  Component makeCategoryMenu() {
    MenuOption option = MenuOption::Horizontal();
    option.entries_option.transform = [this](const EntryState &state) {
      Element e = text(" " + state.label + " ");
      if (state.active) {
        e = e | bold | color(config_.color_scheme);
      }
      if (state.focused) {
        e = e | inverted;
      }
      return e;
    };
    option.on_change = [this] { syncData(); };
    return Menu(&category_entries_, &category_index_, option);
  }

  Component makeSidebarMenu() {
    MenuOption option = MenuOption::Vertical();
    option.entries_option.transform = [this](const EntryState &state) {
      const size_t slot =
          kSidebarScrollSlot + static_cast<size_t>(std::max(0, state.index));
      Element e = Tools::makeScrollText(state.label, kSidebarWidth - 2, state.focused,
                                        slot);
      if (isAddPlaylistEntry(state.index)) {
        e |= reflect(add_playlist_entry_box_);
      }
      if (state.active) {
        e = e | bold | color(config_.color_scheme);
      }
      if (state.focused) {
        e = e | inverted;
      }
      return e;
    };
    option.on_change = [this] { syncData(); };
    option.on_enter = [this] {
      if (isAddPlaylistEntry(sidebar_selected_)) {
        overlayer_.openAddPlaylist();
      }
    };
    return Menu(&sidebar_entries_, &sidebar_selected_, option);
  }

  Component makeSongMenu() {
    MenuOption option = MenuOption::Vertical();
    option.focused_entry = Ref<int>(&song_selected_);
    option.entries_option.transform = [this](const EntryState &state) {
      const size_t slot = kSongScrollSlot + static_cast<size_t>(std::max(0, state.index));
      Element e = Tools::makeScrollText(state.label, songListTextWidth(), state.focused,
                                        slot);
      const bool selected =
          state.index >= 0 && state.index < static_cast<int>(songs_.size()) &&
          selected_song_ids_.count(songs_[state.index].id) > 0;
      if (state.active) {
        e = e | bold | color(config_.color_scheme);
      }
      if (selected || state.focused) {
        e = e | inverted;
      }
      return e;
    };
    return Menu(&song_entries_, &song_selected_, option);
  }

  Component makeTopBar() {
    return Renderer(category_menu_, [this] {
      Element search_hint;
      if (search_active_) {
        search_hint = text(" 搜索：" + search_text_ + "_") | bold | color(config_.color_scheme);
      } else if (isSearching()) {
        search_hint = text(" 搜索：" + search_text_ + "（按 / 修改，Esc 清除）") | dim;
      } else {
        search_hint = text(" 按 / 搜索歌名/歌手/专辑") | dim;
      }
      return hbox({
          text(" 分类：") | bold,
          category_menu_->Render(),
          filler(),
          std::move(search_hint),
      });
    });
  }

  Component makeSidebar() {
    return Renderer(sidebar_menu_, [this] {
      if (sidebar_entries_.empty()) {
        return vbox({text("当前分类暂无内容") | dim | hcenter}) | yframe | yflex | border;
      }
      return sidebar_menu_->Render() | yframe | yflex | border;
    });
  }

  Component makeSongsPanel() {
    return Renderer(song_menu_, [this] {
      const int inner_width = songListTextWidth();
      Elements rows;
      if (sidebar_entries_.empty()) {
        rows.push_back(vbox({text("当前分类暂无内容") | dim | hcenter}) | yframe | yflex);
      } else {
        const string count_text = to_string(songs_.size()) + " 首";
        const int count_width = string_width(count_text);
        const int title_width = std::max(1, inner_width - count_width - 1);
        const string header_text =
            isSearching() ? ("搜索：" + search_text_) : currentGroupName();
        Element title = Tools::makeScrollText(header_text, title_width, false, kHeaderScrollSlot);
        rows.push_back(hbox({std::move(title) | bold | color(config_.color_scheme), filler(),
                             text(count_text) | dim}));
        rows.push_back(separator());
        if (songs_.empty()) {
          const string empty_text = isSearching() ? "没有找到匹配的歌曲" : "该子类暂无歌曲";
          rows.push_back(vbox({text(empty_text) | dim | hcenter}) | yframe | yflex);
        } else {
          rows.push_back(song_menu_->Render() | yframe | yflex);
        }
      }
      return vbox(std::move(rows)) | border;
    });
  }

  Component makeDetails() {
    return Renderer([this] {
      const int info_width = kDetailWidth - 2;
      const PlayLists::Song *song = selectedSong();
      if (song == nullptr) {
        detail_path_.clear();
        return vbox({text("未选择歌曲") | dim | hcenter}) | yframe | yflex | border;
      }

      if (detail_path_ != song->file_path) {
        detail_path_ = song->file_path;
        detail_duration_ms_ = Tools::getSumTimeFromSong(song->file_path);
        detail_lyric_lines_ = Tools::jsonToLyrics(song->lyrics).size();
      }

      Elements rows;
      rows.push_back(text("歌曲详情") | bold | color(config_.color_scheme) | hcenter);
      rows.push_back(separator());
      rows.push_back(
          makeWrappedTitle(song->title.empty() ? "未知歌曲" : song->title, info_width));
      rows.push_back(makeInfoRow("艺术家",
                                 song->artist.empty() ? "未知艺术家" : song->artist,
                                 info_width));
      rows.push_back(makeInfoRow("专辑", song->album.empty() ? "未知专辑" : song->album,
                                 info_width));
      rows.push_back(makeInfoRow("时长", formatDuration(detail_duration_ms_), info_width));
      rows.push_back(
          makeInfoRow("歌词", to_string(detail_lyric_lines_) + " 行", info_width));
      rows.push_back(makeInfoRow("路径", song->file_path, info_width));
      return vbox(std::move(rows)) | yframe | yflex | border;
    });
  }

  bool handleSearchEvent(Event event) {
    if (event.is_mouse() && category_index_ == 0 && !sidebar_entries_.empty() &&
        event.mouse().button == Mouse::Left &&
        event.mouse().motion == Mouse::Pressed &&
        add_playlist_entry_box_.Contain(event.mouse().x, event.mouse().y)) {
      overlayer_.openAddPlaylist();
      return true;
    }
    if (!search_active_) {
      if (!overlayer_.isVisible() &&
          (event == Event::Character('q') || event == Event::Character('Q'))) {
        if (on_quit_) {
          on_quit_();
        }
        return true;
      }
      if (event == Event::Character('/')) {
        search_active_ = true;
        return true;
      }
      if (event == Event::Character('w') || event == Event::Character('W')) {
        if (openOverlay()) {
          return true;
        }
        return false;
      }
      if (event == Event::Escape) {
        selected_song_ids_.clear();
        if (isSearching()) {
          search_text_.clear();
          setSongSelected(0);
          rebuildSongs();
        }
        return true;
      }
      if (song_menu_->Focused()) {
        if (event == Event::Character(' ')) {
          if (song_selected_ >= 0 &&
              song_selected_ < static_cast<int>(songs_.size())) {
            const uint song_id = songs_[song_selected_].id;
            auto it = selected_song_ids_.find(song_id);
            if (it == selected_song_ids_.end()) {
              selected_song_ids_.insert(song_id);
            } else {
              selected_song_ids_.erase(it);
            }
            song_menu_->OnEvent(Event::ArrowDown);
          }
          return true;
        }
        if (event == Event::Character('a')) {
          for (const auto &song : songs_) {
            selected_song_ids_.insert(song.id);
          }
          return true;
        }
        if (event == Event::Character('r')) {
          for (const auto &song : songs_) {
            auto it = selected_song_ids_.find(song.id);
            if (it == selected_song_ids_.end()) {
              selected_song_ids_.insert(song.id);
            } else {
              selected_song_ids_.erase(it);
            }
          }
          return true;
        }
        if (event == Event::Return) {
          if (!songs_.empty()) {
            const uint start_id =
                (song_selected_ >= 0 && song_selected_ < static_cast<int>(songs_.size()))
                    ? static_cast<uint>(song_selected_)
                    : 0;
            audio_.load(songs_, true, start_id);
            if (on_play_) {
              on_play_();
            }
          }
          return true;
        }
        if (event == Event::Character('K') || event == Event::Character('J')) {
          if (loaded_category_ == 0 && !isSearching()) {
            movePlaylistSongs(event == Event::Character('K') ? -1 : 1);
          }
          return true;
        }
      }
      return false;
    }

    if (event.is_character()) {
      search_text_ += event.character();
      setSongSelected(0);
      rebuildSongs();
      return true;
    }
    if (event == Event::Backspace) {
      popUtf8Char(search_text_);
      setSongSelected(0);
      rebuildSongs();
      return true;
    }
    if (event == Event::Return) {
      search_active_ = false;
      return true;
    }
    if (event == Event::Escape) {
      search_active_ = false;
      search_text_.clear();
      selected_song_ids_.clear();
      setSongSelected(0);
      rebuildSongs();
      return true;
    }
    // 方向键仍可用于移动列表焦点，F1/F2 交给页面管理器切换页面
    if (event == Event::ArrowUp || event == Event::ArrowDown ||
        event == Event::ArrowLeft || event == Event::ArrowRight ||
        event == Event::F1 || event == Event::F2) {
      return false;
    }
    return true;
  }

public:
  ViewPagePlaylist(Audio &audio, Config &config, PlayLists &playlists,
                   function<void()> on_play = {}, function<void()> on_quit = {})
      : audio_(audio), config_(config), playlists_(playlists),
        on_play_(std::move(on_play)), on_quit_(std::move(on_quit)),
        overlayer_(
            audio, config, playlists,
            [this] { refreshAfterOverlay(); },
            [this] {
              selected_song_ids_.clear();
              if (on_play_) {
                on_play_();
              }
            },
            [this](uint playlist_id, const string &) {
              refreshAfterPlaylistAdded(playlist_id);
            }) {
    loadData();

    category_menu_ = makeCategoryMenu();
    sidebar_menu_ = makeSidebarMenu();
    song_menu_ = makeSongMenu();
    syncData();

    top_bar_ = makeTopBar();
    sidebar_ = makeSidebar();
    songs_panel_ = makeSongsPanel();
    details_ = makeDetails();

    auto content_menu = Container::Horizontal({sidebar_, songs_panel_});
    auto root_menu = Container::Vertical({top_bar_, content_menu});
    Component page_root =
        Renderer(root_menu, [this] {
          syncData();
          auto top_bar = top_bar_->Render() | size(HEIGHT, EQUAL, 1);
          auto content_row = hbox({
                                  sidebar_->Render() | size(WIDTH, EQUAL, kSidebarWidth),
                                  songs_panel_->Render() | xflex | reflect(songs_panel_box_),
                                  details_->Render() | size(WIDTH, EQUAL, kDetailWidth),
                              }) |
                              yflex;
          return window(text("xtp - 歌单"), vbox({
                                               std::move(top_bar),
                                               separator(),
                                               std::move(content_row),
                                           }));
        }) |
        CatchEvent([this](Event event) { return handleSearchEvent(event); });
    root_ = Modal(page_root, overlayer_.load(), overlayer_.visiblePtr());
  }

  Component load() { return root_; }
};
