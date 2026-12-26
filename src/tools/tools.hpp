#pragma once
#include "../playlists/playlists.hpp"
#include "lyrc/lyrc.hpp"
#include <bits/stdc++.h>
#include <ftxui/ftxui.hpp>
#include <nlohmann/json.hpp>
#include <taglib/fileref.h>
using namespace std;
using namespace ftxui;
using json = nlohmann::json;
namespace fs = filesystem;

namespace Tools {
inline bool isMusic(const fs::path &p) {
  TagLib::FileRef file(p.c_str());
  return !file.isNull();
}
inline PlayLists::Song pathToSong(fs::path path) {
  PlayLists::Song t;
  // 统一存成绝对路径 + 正斜杠，避免 C:\... 与 C:/... 被当成两首歌重复入库
  t.file_path = fs::absolute(path).lexically_normal().generic_string();
  t.title = path.filename().string();

  TagLib::FileRef file(path.c_str());
  if (file.isNull()) {
    return t;
  }

  auto tag = file.tag();
  if (tag != nullptr) {
    if (!tag->title().isEmpty()) {
      t.title = tag->title().to8Bit(true);
    }
    t.artist = tag->artist().to8Bit(true);
    t.album = tag->album().to8Bit(true);
  }

  json lyrics = json::array();
  for (const auto &line : getLyrics(file)) {
    lyrics.push_back({{"start_time", line.start_time}, {"lyrc", line.lyrc}});
  }
  t.lyrics = lyrics.dump();
  return t;
}
// AIGC
// 将JSON歌词还原Lyrc列表
inline vector<Lyrc> jsonToLyrics(const string &text) {
  vector<Lyrc> lines;
  try {
    json parsed = json::parse(text);
    if (!parsed.is_array()) {
      return lines;
    }
    for (const auto &item : parsed) {
      if (!item.is_object())
        continue;
      Lyrc line;
      line.start_time = item.value("start_time", 0);
      line.lyrc = item.value("lyrc", string());
      lines.push_back(std::move(line));
    }
  } catch (const std::exception &) {
  }
  return lines;
}
// 优先读取音频同目录下的同名 .lrc 文件；没有或解析为空时回退到内嵌歌词
inline vector<Lyrc> getLyricsForSong(const string &file_path,
                                     const string &embedded_json) {
  fs::path audio_path(file_path);
  fs::path lrc_path = audio_path;
  lrc_path.replace_extension(".lrc");
  std::error_code ec;
  if (fs::exists(lrc_path, ec) && fs::is_regular_file(lrc_path, ec)) {
    auto lines = getLyricsFromFile(lrc_path);
    if (!lines.empty()) {
      return lines;
    }
  }
  return jsonToLyrics(embedded_json);
}
inline uint getSumTimeFromSong(fs::path path) {
  TagLib::FileRef file(path.c_str());
  if (file.isNull() || file.audioProperties() == nullptr) {
    return 0;
  }
  return static_cast<uint>(file.audioProperties()->lengthInMilliseconds());
}

// AIGC
// 按显示宽度切分文本并生成居中歌词元素，兼顾中英文自动换行
inline Element makeLyricElement(const string &line, int max_width) {
  Elements rows;
  max_width = std::max(1, max_width);

  size_t paragraph_begin = 0;
  while (true) {
    const size_t paragraph_end = line.find('\n', paragraph_begin);
    const string paragraph =
        line.substr(paragraph_begin, paragraph_end == string::npos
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
      rows.push_back(text("") | hcenter);
    } else {
      size_t line_begin = 0;
      while (line_begin < glyphs.size()) {
        int line_width = 0;
        size_t index = line_begin;
        size_t break_at = glyphs.size();
        bool break_after_wide = false;

        while (index < glyphs.size()) {
          const int glyph_width = widths[index];
          if (index > line_begin && line_width + glyph_width > max_width) {
            break;
          }
          line_width += glyph_width;
          if (glyphs[index] == " ") {
            break_at = index;
            break_after_wide = false;
          } else if (glyph_width >= 2) {
            break_at = index + 1;
            break_after_wide = true;
          }
          ++index;
        }

        size_t line_end = index;
        size_t next_begin = index;
        if (index < glyphs.size() && break_at > line_begin && break_at < index) {
          line_end = break_at;
          next_begin = break_at;
          if (!break_after_wide) {
            while (next_begin < glyphs.size() && glyphs[next_begin] == " ") {
              ++next_begin;
            }
          }
        } else if (index < glyphs.size()) {
          while (next_begin < glyphs.size() && glyphs[next_begin] == " ") {
            ++next_begin;
          }
        }

        while (line_end > line_begin && glyphs[line_end - 1] == " ") {
          --line_end;
        }

        string row;
        for (size_t i = line_begin; i < line_end; ++i) {
          row += glyphs[i];
        }
        rows.push_back(text(row) | hcenter);
        line_begin = next_begin;
      }
    }

    if (paragraph_end == string::npos) {
      break;
    }
    paragraph_begin = paragraph_end + 1;
    if (paragraph_begin == line.size()) {
      rows.push_back(text("") | hcenter);
      break;
    }
  }
  if (rows.empty()) {
    rows.push_back(text("") | hcenter);
  }
  return vbox(std::move(rows));
}

// AIGC
// 生成单行滚动文本元素：
// - 文本宽度不超过 max_width 时完整显示；
// - 未选中时静态截断显示；
// - 选中且超宽时延时后逐字循环滚动，展示完整文本。
inline Element makeScrollText(const string &content, int max_width, bool selected,
                              size_t index) {
  static size_t scroll_selected = static_cast<size_t>(-1);
  static std::chrono::steady_clock::time_point scroll_start{};

  long long elapsed_ms = 0;
  if (selected) {
    const auto now = std::chrono::steady_clock::now();
    if (scroll_selected != index) {
      scroll_selected = index;
      scroll_start = now;
    }
    elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                     now - scroll_start)
                     .count();
  } else if (scroll_selected == index) {
    scroll_selected = static_cast<size_t>(-1);
  }

  max_width = std::max(1, max_width);

  vector<string> glyphs;
  vector<int> widths;
  int total_width = 0;
  for (auto &glyph : Utf8ToGlyphs(content)) {
    const int glyph_width = string_width(glyph);
    if (glyph_width == 0) {
      continue;
    }
    glyphs.push_back(std::move(glyph));
    widths.push_back(glyph_width);
    total_width += glyph_width;
  }

  if (total_width <= max_width) {
    return text(content);
  }

  auto make_visible = [&](const vector<string> &seq,
                          const vector<int> &seq_widths, size_t start) {
    string visible;
    int used_width = 0;
    for (size_t step = 0; step < seq.size(); ++step) {
      const size_t index = (start + step) % seq.size();
      if (used_width + seq_widths[index] > max_width) {
        break;
      }
      visible += seq[index];
      used_width += seq_widths[index];
    }
    return visible;
  };

  if (!selected) {
    return text(make_visible(glyphs, widths, 0));
  }

  // 末尾追加间隔，循环滚动时避免歌名首尾直接粘连
  constexpr int kGapWidth = 4;
  vector<string> cycle_glyphs = glyphs;
  vector<int> cycle_widths = widths;
  for (int i = 0; i < kGapWidth; ++i) {
    cycle_glyphs.emplace_back(" ");
    cycle_widths.push_back(1);
  }

  constexpr long long kDelayMs = 300;
  constexpr long long kStepMs = 150;
  size_t start = 0;
  if (elapsed_ms > kDelayMs) {
    const long long steps = (elapsed_ms - kDelayMs) / kStepMs;
    start = static_cast<size_t>(steps) % cycle_glyphs.size();
  }
  return text(make_visible(cycle_glyphs, cycle_widths, start));
}

// 弹层可见时压暗底层页面（终端无半透明，统一用 dim 模拟遮罩）
inline ComponentDecorator DimWhen(function<bool()> visible) {
  return Renderer([visible = std::move(visible)](Element content) {
    return visible() ? (content | dim) : content;
  });
}
} // namespace Tools
