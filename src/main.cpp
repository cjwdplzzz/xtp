#include "audio/audio.hpp"
#include "playlists/playlists.hpp"
#include "views/page_manager.hpp"
#include "tools/command_line.hpp"
#include "tools/config.hpp"
#include "tools/tools.hpp"
#include <bits/stdc++.h>
#include <platformdirs.h>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace std;
using namespace ftxui;
namespace fs = filesystem;
using uint = unsigned int;

namespace {
#ifdef _WIN32
// 判断当前进程是否运行在低完整性级别。
// 例如 exe 所在目录带了 Low Mandatory Label 时，从该目录启动的进程无法写入
// 普通用户目录，SQLite 会报 "attempt to write a readonly database"。
bool isLowIntegrityProcess() {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
    return false;
  }
  DWORD length = 0;
  GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &length);
  bool is_low = false;
  if (length > 0) {
    std::vector<BYTE> buffer(length);
    if (GetTokenInformation(token, TokenIntegrityLevel, buffer.data(), length,
                            &length)) {
      auto *label = reinterpret_cast<TOKEN_MANDATORY_LABEL *>(buffer.data());
      const DWORD count = *GetSidSubAuthorityCount(label->Label.Sid);
      const DWORD rid = *GetSidSubAuthority(label->Label.Sid, count - 1);
      is_low = rid < SECURITY_MANDATORY_MEDIUM_RID;
    }
  }
  CloseHandle(token);
  return is_low;
}
#endif

fs::path userConfigPath() {
#ifdef _WIN32
  // 低完整性进程无法写 ~/.config 等普通用户目录，但可以写 AppData\LocalLow。
  if (isLowIntegrityProcess()) {
    if (const char *profile = getenv("USERPROFILE"); profile && *profile) {
      return fs::path(profile) / "AppData" / "LocalLow" / "xtp";
    }
  }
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
  Audio.load(PlayLists.getSongsInPlaylist(Config.default_playlist), true, 0);

  // 创建页面并开启页面循环
  ViewPageManager::run(Audio, Config, PlayLists);
  return 0;
}
