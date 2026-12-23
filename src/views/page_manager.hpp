#pragma once
#include "playing_page.hpp"
#include "playlist_page.hpp"
#include "welcome_page.hpp"
#include <atomic>
#include <chrono>
#include <ftxui/ftxui.hpp>
#include <thread>

using namespace ftxui;

// 页面管理器：负责播放页与歌单页之间的切换
class ViewPageManager {
public:
  enum class Page {
    Playing = 0,
    Playlist = 1,
    Splash = 2,
  };

private:
  int active_page_ = static_cast<int>(Page::Splash);
  std::atomic<int> visible_page_{static_cast<int>(Page::Splash)};
  Audio &audio_;
  ViewPagePlaying playing_page_;
  ViewPagePlaylist playlist_page_;
  ViewPageWelcome welcome_page_;
  Component root_;
  ftxui::App *app_ = nullptr;
  std::chrono::steady_clock::time_point splash_start_ =
      std::chrono::steady_clock::now();

  void requestQuit() {
    if (audio_.is_playing) {
      audio_.toggle();
    }
    if (app_) {
      app_->Exit();
    }
  }

public:
  ViewPageManager(Audio &audio, Config &config, PlayLists &playlists)
      : audio_(audio),
        playing_page_(audio, config, [this] { requestQuit(); }),
        playlist_page_(audio, config, playlists, [this] { switchTo(Page::Playing); },
                       [this] { requestQuit(); }) {
    Component tabs = Container::Tab(
        {playing_page_.load(), playlist_page_.load(), welcome_page_.load()}, &active_page_);
    root_ = tabs | CatchEvent([this](Event e) {
      // 启动欢迎页：任意键/鼠标跳过，约 3 秒后自动进入播放页
      if (active_page_ == static_cast<int>(Page::Splash)) {
        if (e == Event::Custom) {
          const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - splash_start_)
                                   .count();
          if (elapsed >= xtp_welcome::kSplashDurationMs) {
            switchTo(Page::Playing);
          }
        } else {
          switchTo(Page::Playing);
        }
        return true;
      }
      // F1：播放页；F2：歌单页
      if (e == Event::F1) {
        switchTo(Page::Playing);
        return true;
      }
      if (e == Event::F2) {
        switchTo(Page::Playlist);
        return true;
      }
      // 歌曲播放结束：在界面线程按当前播放模式自动切歌/循环
      if (e == Event::Custom) {
        audio_.handleTrackFinished();
        return false;
      }
      return false;
    });
  }

  void switchTo(Page page) {
    active_page_ = static_cast<int>(page);
    visible_page_.store(active_page_);
  }

  // 刷新线程约 10fps 调用：播放页帧逻辑不因切页而停止，歌单页可选刷新
  void refreshFrames() {
    playing_page_.refreshFrames();
  }

  Component load() { return root_; }

  // 开启全屏页面循环
  void loop() {
    ftxui::App app = ftxui::App::Fullscreen();
    app_ = &app;
    std::atomic<bool> quit = false;
    std::thread refresh_thread([&] {
      int frame_tick = 0;
      while (!quit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
        // 约每 100ms 采样/推进一次，约 10fps
        if (++frame_tick >= 3) {
          frame_tick = 0;
          refreshFrames();
          // 播放页需要实时刷新频谱；歌单页内容静态，不再定时重绘
          // （持续重绘会让中文输入法候选框闪烁）
        }
        const int page = visible_page_.load();
        if (page == static_cast<int>(Page::Splash) ||
            page == static_cast<int>(Page::Playing) || audio_.hasFinishedTrack()) {
          app.Post(ftxui::Event::Custom);
        }
      }
    });
    app.Loop(root_);
    quit = true;
    refresh_thread.join();
    app_ = nullptr;
  }

  // 创建页面并运行页面循环
  static void run(Audio &audio, Config &config, PlayLists &playlists) {
    ViewPageManager manager(audio, config, playlists);
    manager.loop();
  }
};
