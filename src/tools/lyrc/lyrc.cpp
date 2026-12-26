// AIGC
#include "lyrc.hpp"

#include <taglib/tag.h>
#include <taglib/toolkit/tpropertymap.h>
#include <taglib/mpeg/mpegfile.h>
#include <taglib/mpeg/id3v2/id3v2tag.h>
#include <taglib/mpeg/id3v2/frames/unsynchronizedlyricsframe.h>
#include <taglib/flac/flacfile.h>
#include <taglib/ogg/vorbis/vorbisfile.h>
#include <taglib/ogg/opus/opusfile.h>
#include <taglib/ogg/xiphcomment.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <regex>

namespace {

bool equalsIgnoreCase(const TagLib::String& lhs, const char* rhs) {
    return lhs.upper() == TagLib::String(rhs, TagLib::String::UTF8).upper();
}

// ---------- LRC 解析 ----------
void parseLrcString(const std::string& raw, std::vector<Lyrc>& out) {
    if (raw.empty()) return;

    // 有些标签会带 UTF-8 BOM，先去掉，否则第一行无法被识别。
    std::string content = raw;
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        content.erase(0, 3);
    }

    static const std::regex timeTag(
        R"(\[(\d{1,3}):(\d{2})(?:\.(\d{1,3}))?\])");

    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) {
        // 兼容 CRLF 文件。
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        // 跳过空行和开头空白，便于处理部分标签中的缩进。
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        line.erase(0, first);
        if (line.empty() || line[0] != '[') continue;

        std::sregex_iterator begin(line.begin(), line.end(), timeTag);
        std::sregex_iterator end;
        if (begin == end) continue;

        std::vector<int> times;
        size_t lastPos = 0;

        for (auto it = begin; it != end; ++it) {
            const std::smatch& m = *it;

            int min = 0;
            int sec = 0;
            int ms = 0;

            try {
                min = std::stoi(m[1].str());
                sec = std::stoi(m[2].str());
                if (m[3].matched) {
                    const std::string msStr = m[3].str();
                    ms = std::stoi(msStr);
                    if (msStr.size() == 1) {
                        ms *= 100;
                    } else if (msStr.size() == 2) {
                        ms *= 10;
                    }
                }
            } catch (const std::exception&) {
                continue;
            }

            times.push_back((min * 60 + sec) * 1000 + ms);
            lastPos = static_cast<size_t>(m.position() + m.length());
        }

        if (times.empty()) continue;

        std::string text = line.substr(lastPos);
        const size_t textStart = text.find_first_not_of(" \t");
        if (textStart == std::string::npos) continue;
        text = text.substr(textStart);

        for (int t : times) {
            out.push_back({t, text});
        }
    }
}

// ---------- MP3 (ID3v2 USLT) ----------
std::string readMp3Lyrics(TagLib::MPEG::File* file) {
    if (!file || !file->hasID3v2Tag()) return {};
    TagLib::ID3v2::Tag* tag = file->ID3v2Tag();
    if (!tag) return {};

    TagLib::ID3v2::FrameList frames = tag->frameList("USLT");
    for (auto it = frames.begin(); it != frames.end(); ++it) {
        auto* uslt = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame*>(*it);
        if (uslt) {
            std::string text = uslt->text().to8Bit(true);
            if (!text.empty()) return text;
        }
    }
    return {};
}

// ---------- FLAC / OGG (XiphComment) ----------
std::string readXiphLyrics(TagLib::Ogg::XiphComment* comment) {
    if (!comment) return {};

    static const char* fields[] = {
        "LYRICS", "UNSYNCEDLYRICS", "SYNCEDLYRICS", "LYRIC"
    };

    const auto& map = comment->fieldListMap();
    for (const char* field : fields) {
        auto it = map.find(field);
        if (it != map.end() && !it->second.isEmpty()) {
            return it->second.front().to8Bit(true);
        }

        // 个别文件会使用不同大小写，做一次大小写不敏感的回退查找。
        for (auto mapIt = map.begin(); mapIt != map.end(); ++mapIt) {
            if (equalsIgnoreCase(mapIt->first, field) &&
                !mapIt->second.isEmpty()) {
                return mapIt->second.front().to8Bit(true);
            }
        }
    }
    return {};
}

std::string findLyricsProperty(const TagLib::PropertyMap& props) {
    static const char* keys[] = {
        "LYRICS", "UNSYNCEDLYRICS", "SYNCEDLYRICS", "LYRIC"
    };

    for (const char* key : keys) {
        auto it = props.find(key);
        if (it != props.end() && !it->second.isEmpty()) {
            return it->second.front().to8Bit(true);
        }

        for (auto propIt = props.begin(); propIt != props.end(); ++propIt) {
            if (equalsIgnoreCase(propIt->first, key) &&
                !propIt->second.isEmpty()) {
                return propIt->second.front().to8Bit(true);
            }
        }
    }
    return {};
}

} // namespace

// ---------- 公开接口 ----------
std::vector<Lyrc> getLyrics(TagLib::FileRef file) {
    std::vector<Lyrc> result;
    TagLib::File* rawFile = file.file();
    if (file.isNull() || !rawFile) return result;

    std::string rawLyrics;

    // 1. 通用 properties() 快速路径
    rawLyrics = findLyricsProperty(rawFile->properties());

    // 2. 按格式走底层标签
    if (rawLyrics.empty()) {
        if (auto* mpeg = dynamic_cast<TagLib::MPEG::File*>(rawFile)) {
            rawLyrics = readMp3Lyrics(mpeg);
        } else if (auto* flac = dynamic_cast<TagLib::FLAC::File*>(rawFile)) {
            if (flac->hasXiphComment()) {
                rawLyrics = readXiphLyrics(flac->xiphComment());
            }
        } else if (auto* vorbis = dynamic_cast<TagLib::Ogg::Vorbis::File*>(rawFile)) {
            rawLyrics = readXiphLyrics(vorbis->tag());
        } else if (auto* opus = dynamic_cast<TagLib::Ogg::Opus::File*>(rawFile)) {
            rawLyrics = readXiphLyrics(opus->tag());
        }
    }

    // 3. 解析 + 排序
    if (!rawLyrics.empty()) {
        parseLrcString(rawLyrics, result);
        std::sort(result.begin(), result.end(),
                  [](const Lyrc& a, const Lyrc& b) {
                      return a.start_time < b.start_time;
                  });
    }
    return result;
}

std::vector<Lyrc> getLyricsFromFile(const std::filesystem::path& lrc_path) {
    std::vector<Lyrc> result;
    std::ifstream in(lrc_path, std::ios::binary);
    if (!in) return result;

    std::ostringstream ss;
    ss << in.rdbuf();
    parseLrcString(ss.str(), result);
    std::sort(result.begin(), result.end(),
              [](const Lyrc& a, const Lyrc& b) {
                  return a.start_time < b.start_time;
              });
    return result;
}
