// AIGC
#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <taglib/fileref.h>

struct Lyrc {
    int start_time = 0;   // 毫秒
    std::string lyrc;     // 歌词文本
};

// 支持 MP3 / FLAC / OGG(Vorbis/Opus) 的内嵌 LRC 歌词
// 返回按 start_time 升序排序的结果；无歌词时返回空 vector
std::vector<Lyrc> getLyrics(TagLib::FileRef file);

// 读取外置 .lrc 歌词文件（UTF-8 / UTF-8 BOM，支持 [mm:ss.xx] 时间标签）
std::vector<Lyrc> getLyricsFromFile(const std::filesystem::path& lrc_path);
