#pragma once
#include <ftxui/ftxui.hpp>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

using namespace ftxui;

namespace xtp_welcome {
inline constexpr int kSplashDurationMs = 3000;
}

// 启动欢迎页：渐变 ASCII 艺术字（伪物）+ 定时自动进入 + 任意键跳过
class ViewPageWelcome {
private:
  Component root_;

public:
  ViewPageWelcome() {
    const auto start = std::chrono::steady_clock::now();
    root_ = Renderer([start] {
      static const std::vector<std::string> art = {
          "     ████       ████                ████     ████",
          "     ████ ███   ████                ████     ████",
          "    █████ █████ ████            ███ ████    █████",
          "    ████    █   ████            ███ █████  █████████████████",
          "   █████ ████████████████████   ████████████████████████████",
          "  ██████ ████████████████████   █████████████  ███  ███ ████",
          " ███████       █████     ████  ███  ████   █  ████ ████ ████",
          "████████       ████      ████       ████     ████  ███  ████",
          " ███████       ████████  ████       ███████ ████  ████  ████",
          " █  ████      ████ ██████████  ████████████████  ████   ████",
          "    ████     █████   ████████  ███████████████  █████   ████",
          "    ████    █████        ████       ████       █████    ████",
          "    ████   █████        ████        ████     ██████    █████",
          "    ████ ██████   ██████████        ████   ██████ █████████",
          "    █████████     █████████         ████  █████   █████████",
          "    ████  ██       ██████           ████    █",
      };
      const double t =
          std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      static const std::vector<Color> palette = {
          Color::MagentaLight, Color::Magenta, Color::BlueLight,
          Color::CyanLight,    Color::Cyan,    Color::GreenLight,
      };
      const int shift =
          static_cast<int>(t * 2.0) % static_cast<int>(palette.size());
      Elements rows;
      rows.push_back(text(""));
      Elements art_rows;
      for (size_t i = 0; i < art.size(); ++i) {
        const Color c = palette[(static_cast<int>(i) + shift) %
                                static_cast<int>(palette.size())];
        art_rows.push_back(text(art[i]) | bold | color(c));
      }
      rows.push_back(vbox(std::move(art_rows)) | hcenter);
      rows.push_back(text(""));
      rows.push_back(text("X T P  ·  终 端 音 乐 播 放 器") | bold |
                     color(Color::CyanLight) | hcenter);
      rows.push_back(text(""));
      rows.push_back(text("—  由  伪 物  团 队 打 造  —") | color(Color::MagentaLight) |
                     hcenter);
      rows.push_back(text(""));
      const int elapsed_ms = static_cast<int>(t * 1000.0);
      int remaining = (xtp_welcome::kSplashDurationMs - elapsed_ms + 999) / 1000;
      if (remaining < 1) {
        remaining = 1;
      }
      rows.push_back(text("按任意键跳过  ·  " + std::to_string(remaining) + " 秒后自动进入") |
                     dim | color(Color::GrayLight) | hcenter);
      rows.push_back(text("Q 键可随时退出播放器") | dim | color(Color::GrayDark) |
                     hcenter);
      return vbox(std::move(rows)) | center;
    });
  }

  Component load() { return root_; }
};
