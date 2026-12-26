#include "audio/audio.hpp"
#include "playlists/playlists.hpp"
#include "views/page_manager.hpp"
#include "tools/command_line.hpp"
#include "tools/config.hpp"
#include "tools/tools.hpp"
#include <bits/stdc++.h>
#include <platformdirs.h>

using namespace std;
using namespace ftxui;
namespace fs = filesystem;
using uint = unsigned int;

namespace {
fs::path userConfigPath() {
#ifdef _WIN32
  // Windows 下也遵循 ~/.config/xtp，与类 Unix 平台的默认路径保持一致
  if (const char *xdg = getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
    return fs::path(xdg) / "xtp";
  }
  if (const char *profile = getenv("USERPROFILE"); profile && *profile) {
    return fs::path(profile) / ".config" / "xtp";
  }
#endif
  // 无法获取用户目录时退回 platformdirs 的平台默认路径
  return platformdirs::user_config_path("xtp");
}
} // namespace

int main(int argc, char *argv[]) {
  // 处理命令行输入
  CommandLine Cli_args;
  if (!Cli_args.parse(argc, argv)) {
    return 0;
  }
  // 处理配置文件
  fs::path config_path = userConfigPath();
  if (!fs::exists(config_path)) {
    std::error_code ec;
    fs::create_directories(config_path, ec);
    if (ec) {
      // 自定义路径不可用时放弃，回退到 platformdirs 的默认目录
      config_path = platformdirs::user_config_path("xtp");
      fs::create_directories(config_path);
    }
  }
  Config Config(config_path / "config.json");
  PlayLists PlayLists(config_path / "playlists.db");
  Audio Audio;

  // 确保默认歌单存在，避免 addSongToPlaylist 触发外键失败
  PlayLists.ensurePlaylist(Config.default_playlist, "默认歌单");

  // 处理add模式：导入歌曲并加入默认歌单
  auto add_song = [&](const fs::path &p) {
    if (!Tools::isMusic(p)) {
      return;
    }
    uint song_id = PlayLists.addSong(Tools::pathToSong(p));
    if (song_id != 0) {
      PlayLists.addSongToPlaylist(Config.default_playlist, song_id);
    }
  };

  if (!Cli_args.musicAdd().empty()) {
    fs::path path = Cli_args.musicAdd();
    if (fs::exists(path)) {
      if (fs::is_directory(path)) {
        for (const auto &entry : fs::directory_iterator(path)) {
          if (fs::is_regular_file(entry.path())) {
            add_song(entry.path());
          }
        }
      } else {
        add_song(path);
      }
    }
  }

  // 加载默认歌单
  // 启动时不自动播放，避免开屏页背景音乐提前响起；用户按空格即可开始
  Audio.load(PlayLists.getSongsInPlaylist(Config.default_playlist), false, 0);

  // 创建页面并开启页面循环
  ViewPageManager::run(Audio, Config, PlayLists);
  return 0;
}
