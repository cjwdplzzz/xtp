#pragma once
#include "../tools/config.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <ftxui/ftxui.hpp>
#include <string>
#include <vector>

using namespace ftxui;

class ViewPageWelcome {
  static constexpr int kSplashDurationMs = 10000;

  Config &config_;
  std::chrono::steady_clock::time_point start_ =
      std::chrono::steady_clock::now();
  Component root_;

  long long elapsed() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start_)
        .count();
  }

  Element renderArt() const {
    static const std::array<std::string, 15> art = {
        " ⠀⠀⠀⠀⢀⡤⠒⠊⠉⠒⠢⣄⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀",
        " ⠀⠀⠀⢀⠎⠀⠀⠀⠀⠀⠀⠀⠑⠢⠄⣀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀",
        " ⠀⠀⠀⢎⠀⠀⠀⠐⠈⠁⠀⠀⠀⠀⠀⠀⠉⠢⢄⠀⠀⠀⠀⠀⠀⠀⠀",
        " ⠀⠀⠀⠈⢢⢀⠀⢀⣠⣷⠀⠀⠀⠀⠀⠀⠀⠀⠀⠱⡄⠀⠀⠀⠀⠀⠀",
        " ⠀⠀⠀⠀⡰⠑⠽⣯⡿⠋⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠸⡄⠀⠀⠀⠀⠀",
        " ⠀⠀⠀⡰⠁⠀⠀⠉⠩⠥⠞⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⢻⢆⠀⠀⠀⠀",
        " ⠀⠀⢠⠃⠀⢀⡀⠀⠀⠀⠀⠀⠀⠀⠀⠀⣆⠀⠀⠀⠀⢸⡈⢆⠀⠀⠀",
        " ⠀⠀⢸⠀⠀⠼⡇⠀⠀⠀⠀⠀⠀⠀⠀⠀⡹⠖⠀⠀⠀⢰⠆⠈⣆⠀⠀",
        " ⠀⠀⠸⡀⠀⠀⢃⠀⠀⠀⠀⠀⠀⠀⢠⠊⠀⠀⠀⠀⠀⡜⠀⠀⢸⠀⠀",
        " ⠀⠀⠀⠑⣄⠀⢸⣤⡖⠀⠀⢦⣤⠐⠁⠀⠀⠀⢀⠤⠊⠀⠀⠀⢀⠄⠀",
        " ⠀⠀⠀⠀⠈⠑⢾⣿⣿⣖⣾⣿⣿⣆⣀⠤⠐⠊⠁⠀⠀⠀⠀⠀⢸⠀⠀",
        " ⠀⠀⠀⠀⠀⠀⠈⢏⠻⠟⠙⠹⠛⠁⠀⠀⠀⠀⠀⠀⠀⠀⠀⢠⠃⠀⠀",
        " ⠀⠀⠀⠀⠀⠀⠀⢠⠗⢄⡀⠀⠀⠀⠀⠀⣀⡴⠊⠀⠀⠀⢰⠁⠀⠀⠀",
        " ⠀⠀⠀⠀⠀⠀⠀⡌⠀⠀⠙⠳⣶⡤⠠⠤⠛⡄⠀⠀⠀⠀⡎⠀⠀⠀⠀",
        " ⠀⠀⠀⠀⠀⠀⠀⢃⠀⠀⠀⢠⠎⠀⠀⠀⠀⢇⠀⠀⠀⠐⡇⠀⠀⠀⠀",
    };
    const auto &th = Config::themes()[config_.themeIndex()];
    Elements rows;
    for (int i = 0; i < static_cast<int>(art.size()); ++i) {
      float t = art.size() <= 1 ? 0.0f
                                : static_cast<float>(i) / (art.size() - 1);
      Color c = t <= 0.5f ? Color::Interpolate(t * 2.0f, th.low, th.mid)
                          : Color::Interpolate((t - 0.5f) * 2.0f, th.mid,
                                               th.high);
      rows.push_back(text(art[i]) | color(c));
    }
    return vbox(std::move(rows)) | hcenter;
  }

  int remainingSeconds() const {
    long long ms = elapsed();
    long long left = kSplashDurationMs - ms;
    if (left < 0) {
      left = 0;
    }
    return static_cast<int>((left + 999) / 1000);
  }

public:
  explicit ViewPageWelcome(Config &config) : config_(config) {
    root_ = Renderer([this] {
      const auto &th = Config::themes()[config_.themeIndex()];
      int sec = remainingSeconds();
      std::string hint =
          sec > 0 ? "按任意键跳过  ·  " + std::to_string(sec) +
                        " 秒后自动进入"
                  : "正在进入播放器 ...";
      return vbox({
                 filler(),
                 renderArt(),
                 filler(),
                 text("XTP · 终端音乐播放器") | bold | color(th.accent) |
                     hcenter,
                 text("由 伪物 团队 打造") | color(th.mid) | hcenter,
                 text("") | size(HEIGHT, EQUAL, 1),
                 text(hint) | dim | hcenter,
                 text("Q 键退出播放器") | dim | hcenter,
                 filler(),
             }) |
             bgcolor(Color::Black);
    });
  }

  Component load() { return root_; }

  void restart() { start_ = std::chrono::steady_clock::now(); }

  bool finished() const { return elapsed() >= kSplashDurationMs; }

  int countdownSeconds() const { return remainingSeconds(); }
};
