#pragma once
#include "../audio/audio.hpp"
#include "../frames/frames.h"
#include "../tools/config.hpp"
#include "../tools/tools.hpp"
#include <ftxui/ftxui.hpp>

using namespace ftxui;

class ViewPagePlaying {
private:
  static constexpr int kSidebarWidth = 32;
  static constexpr int kLyricsWidth = 32;

  Audio &audio_;
  Config &config_;
  // 动画帧保存/回放（本分支功能）
  FrameRecorder frame_recorder_{100}; // 10fps 最多录 100 帧，约 10 秒
  FramePlayer frame_player_;
  string frame_status_;

  Component sidebar_;
  Component sidebar_buttons_;
  vector<uint> sidebar_song_ids_;
  int sidebar_selected_ = 0;
  Component control_bar_;
  Component visible_bar_;
  Component lyrics_;
  Component progress_bar_;
  Component root_;

  static constexpr float kSpeedSteps[3] = {1.0f, 1.5f, 2.0f};

  string duration_path_;
  uint duration_ms_ = 0;
  string lyrics_song_path_;
  string lyrics_source_;
  vector<Lyrc> lyric_lines_;

  void cycleSpeed(int dir) {
    int idx = 0;
    for (int i = 0; i < 3; ++i) {
      if (std::fabs(audio_.speed - kSpeedSteps[i]) < 0.01f) {
        idx = i;
        break;
      }
    }
    idx = (idx + dir + 3) % 3;
    audio_.setSpeed(kSpeedSteps[idx]);
  }

  void seekByMs(long long delta) {
    if (audio_.music_list.empty()) {
      return;
    }
    if (duration_ms_ == 0 && audio_.playid < audio_.music_list.size()) {
      duration_ms_ = Tools::getSumTimeFromSong(
          audio_.music_list[audio_.playid].file_path);
    }
    long long target =
        static_cast<long long>(audio_.getPositionMs()) + delta;
    if (target < 0) {
      target = 0;
    }
    if (duration_ms_ > 0 &&
        target > static_cast<long long>(duration_ms_)) {
      target = duration_ms_;
    }
    audio_.seekToMs(static_cast<uint32_t>(target));
  }

  void rebuildSidebar() {
    sidebar_song_ids_.clear();
    sidebar_song_ids_.reserve(audio_.music_list.size());
    for (const auto &song : audio_.music_list) {
      sidebar_song_ids_.push_back(song.id);
    }
    vector<Component> buttons;
    if (audio_.music_list.empty()) {
      buttons.push_back(Button("无播放列表", [] {}, ButtonOption::Ascii()));
    } else {
      for (size_t i = 0; i < audio_.music_list.size(); ++i) {
        ButtonOption button_option = ButtonOption::Ascii();
        button_option.transform = [this, i](const EntryState &state) {
          Element e = Tools::makeScrollText(state.label, kSidebarWidth - 2,
                                            state.focused, i);
          if (i == audio_.playid) {
            e = e | color(config_.color_scheme);
          }
          if (state.focused) {
            e = e | inverted;
          }
          return e;
        };
        buttons.push_back(Button(audio_.music_list[i].title, [this, i] {
          audio_.switchById(static_cast<uint>(i));
        }, button_option));
      }
    }

    if (audio_.music_list.empty()) {
      sidebar_selected_ = 0;
    } else {
      sidebar_selected_ = std::clamp(
          static_cast<int>(audio_.playid), 0,
          static_cast<int>(audio_.music_list.size()) - 1);
    }
    sidebar_buttons_ = Container::Vertical(std::move(buttons), &sidebar_selected_);
    if (!sidebar_) {
      sidebar_ = Renderer(sidebar_buttons_, [this] {
        return sidebar_buttons_->Render() | yframe | yflex | border;
      });
    } else {
      sidebar_->DetachAllChildren();
      sidebar_->Add(sidebar_buttons_);
    }
  }

  void syncSidebar() {
    if (sidebar_buttons_ &&
        sidebar_song_ids_.size() == audio_.music_list.size()) {
      bool same = true;
      for (size_t i = 0; i < sidebar_song_ids_.size(); ++i) {
        if (sidebar_song_ids_[i] != audio_.music_list[i].id) {
          same = false;
          break;
        }
      }
      if (same) {
        return;
      }
    }
    rebuildSidebar();
  }

  Component makeControlBar() {
    Component control_menu =
        Container::Horizontal({Button("上一首", [&] { audio_.pre(); }, ButtonOption::Ascii()),
                               Button("暂停/播放", [&] { audio_.toggle(); }, ButtonOption::Ascii()),
                               Button("下一首", [&] { audio_.next(); }, ButtonOption::Ascii())});
    return Renderer(control_menu, [control_menu]() {
      return hbox({control_menu->Render() | xflex}) |
             size(HEIGHT, EQUAL, 1);
    });
  }

  Component makeVisibleBar() {
    return Renderer([&] {
      Elements v_gauges;
      auto data_col = frame_player_.active() ? frame_player_.bars() : audio_.getVisualizerBars();
      const size_t n = data_col.size();
      for (size_t c = 0; c < n; ++c) {
        // 横向渐变：最左 low → 中间 mid → 最右 high（每套主题三色）
        float t = n > 1 ? static_cast<float>(c) / static_cast<float>(n - 1)
                        : 0.0f;
        v_gauges.push_back(gaugeUp(data_col[c]) |
                           color(config_.spectrumColor(t)) | flex);
      }
      return hbox(std::move(v_gauges)) | flex | border;
    });
  }

  Component makeLyricsShow() {
    return Renderer([&]() {
      if (audio_.music_list.empty() || audio_.playid >= audio_.music_list.size()) {
        return vbox({text("NO FILE") | hcenter}) | frame | flex | border;
      }
      const auto &song = audio_.music_list[audio_.playid];
      if (song.file_path != lyrics_song_path_ || song.lyrics != lyrics_source_) {
        lyrics_song_path_ = song.file_path;
        lyrics_source_ = song.lyrics;
        lyric_lines_ = Tools::getLyricsForSong(song.file_path, lyrics_source_);
      }

      Elements v_lyrics_ros;
      const uint32_t pos = audio_.getPositionMs();
      size_t current = 0;
      for (size_t i = 0; i < lyric_lines_.size(); ++i) {
        if (lyric_lines_[i].start_time <= static_cast<int>(pos)) {
          current = i;
        } else {
          break;
        }
      }
      for (size_t i = 0; i < lyric_lines_.size(); ++i) {
        Element lyric = Tools::makeLyricElement(lyric_lines_[i].lyrc, kLyricsWidth - 2);
        if (i == current) {
          lyric = lyric | color(config_.color_scheme) | focus;
        }
        v_lyrics_ros.push_back(std::move(lyric));
      }
      return vbox(std::move(v_lyrics_ros)) | frame | flex | border;
    });
  }

  Component makeProgressBar() {
    return Renderer([&] {
      const string mode_text =
          " 模式:" + string(audio_.playModeName()) + "(m) ";
      if (audio_.music_list.empty() || audio_.playid >= audio_.music_list.size()) {
        char speed_buf[32];
        snprintf(speed_buf, sizeof(speed_buf), " 速度:%.1fx(+/-) ", audio_.speed);
        return hbox({text(frame_status_ + " ") | color(Color::Yellow),
                     text(speed_buf) | color(Color::Cyan),
                     text(mode_text) | color(Color::Magenta),
                     text("0%") | size(WIDTH, EQUAL, 3), gaugeRight(0)});
      }

      const auto &play_now = audio_.music_list[audio_.playid];
      if (play_now.file_path != duration_path_) {
        duration_path_ = play_now.file_path;
        duration_ms_ = Tools::getSumTimeFromSong(play_now.file_path);
      }

      int data_progress = 0;
      if (duration_ms_ > 0) {
        data_progress = static_cast<int>(audio_.getPositionMs() * 100.0f / duration_ms_);
        data_progress = std::clamp(data_progress, 0, 100);
      }
      char speed_buf[32];
      snprintf(speed_buf, sizeof(speed_buf), " 速度:%.1fx(+/-) ", audio_.speed);
      return hbox({text(frame_status_ + " ") | color(Color::Yellow),
                   text(speed_buf) | color(Color::Cyan),
                   text(mode_text) | color(Color::Magenta),
                   text(to_string(data_progress) + "%") | size(WIDTH, EQUAL, 3),
                   gaugeRight(data_progress / 100.0f)});
    });
  }

public:
  ViewPagePlaying(Audio &audio, Config &config) : audio_(audio), config_(config) {
    syncSidebar();
    control_bar_ = makeControlBar();
    visible_bar_ = makeVisibleBar();
    lyrics_ = makeLyricsShow();
    progress_bar_ = makeProgressBar();

    auto root_menu = Container::Vertical({sidebar_, control_bar_});
    root_ = Renderer(root_menu, [&] {
      syncSidebar();
      auto sidebar_column =
          vbox({sidebar_->Render(), control_bar_->Render()}) | size(WIDTH, EQUAL, kSidebarWidth);
      auto visualizer_column = visible_bar_->Render() | xflex;
      auto lyrics_column = lyrics_->Render() | size(WIDTH, EQUAL, kLyricsWidth) | align_right;
      return window(text("xtp - 播放"),
                    vbox({hbox({std::move(sidebar_column), std::move(visualizer_column),
                                std::move(lyrics_column)}) |
                              yflex,
                          progress_bar_->Render() | size(HEIGHT, EQUAL, 1)}));
    });
    root_ = root_ | CatchEvent([this](Event e) {
      if (e == Event::Character(' ')) {
        audio_.toggle();
        return true;
      }
      // +/-：在 1.0x / 1.5x / 2.0x 之间切换播放倍速
      if (e == Event::Character('+') || e == Event::Character('=')) {
        cycleSpeed(1);
        return true;
      }
      if (e == Event::Character('-') || e == Event::Character('_')) {
        cycleSpeed(-1);
        return true;
      }
      // , / .：快退 / 快进 5 秒
      if (e == Event::Character(',') || e == Event::Character('<')) {
        seekByMs(-5000);
        return true;
      }
      if (e == Event::Character('.') || e == Event::Character('>')) {
        seekByMs(5000);
        return true;
      }
      // m：切换播放模式（顺序播放/列表循环/单曲循环/随机播放）
      if (e == Event::Character('m') || e == Event::Character('M')) {
        audio_.cyclePlayMode();
        return true;
      }
      // F：第一次按开始录制，再按一次停止并保存到 frames.txt
      if (e == Event::Character('f') || e == Event::Character('F')) {
        if (!frame_recorder_.active()) {
          frame_recorder_.start();
          frame_status_ = "[录制中]";
        } else {
          frame_recorder_.stop();
          const size_t frames = frame_recorder_.count();
          if (frames == 0) {
            frame_status_ = "[没有录到帧]";
          } else if (frame_recorder_.save("frames.txt")) {
            frame_status_ = "[已保存 " + to_string(frames) + " 帧到 frames.txt]";
          } else {
            frame_status_ = "[保存 frames.txt 失败]";
          }
        }
        return true;
      }
      // R：第一次按加载 frames.txt 并循环回放，再按一次停止
      if (e == Event::Character('r') || e == Event::Character('R')) {
        if (frame_player_.active()) {
          frame_player_.stop();
          frame_status_ = "[回放已停止]";
        } else if (frame_player_.load("frames.txt")) {
          frame_player_.start();
          frame_status_ = "[回放中，" + to_string(frame_player_.count()) + " 帧]";
        } else {
          frame_status_ = "[回放失败：没有可用的 frames.txt]";
        }
        return true;
      }
      return false;
    });
  }

  // 刷新线程约 10fps 调用：采样频谱或推进回放帧
  void refreshFrames() {
    if (frame_recorder_.active()) {
      frame_recorder_.push(audio_.getVisualizerBars());
    }
    if (frame_player_.active()) {
      frame_player_.tick();
    }
  }

  Component load() { return root_; }
};
