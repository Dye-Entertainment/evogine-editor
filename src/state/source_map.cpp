#include "source_map.h"

#include "compiled/warning_off.h"
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
struct Segment
{
    Int32 generatedColumn{0};
    Int32 source{-1};
    Int32 line{0};
};

struct SourceMap
{
    std::filesystem::file_time_type modified;
    std::vector<std::filesystem::path> sources;
    // Per generated line (0-based), its segments in column order
    std::vector<std::vector<Segment>> lines;
};

Int32 Base64Value(const Char c)
{
    if (c >= 'A' && c <= 'Z')
    {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z')
    {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9')
    {
        return c - '0' + 52;
    }
    if (c == '+')
    {
        return 62;
    }
    if (c == '/')
    {
        return 63;
    }
    return -1;
}

// Reads one base64 VLQ number of a "mappings" segment
Bool ReadVlq(const std::string &text, size_t &position, Int32 &value)
{
    Int32 result = 0;
    Int32 shift = 0;
    while (position < text.size())
    {
        const Int32 digit = Base64Value(text[position++]);
        if (digit < 0)
        {
            return false;
        }
        result += (digit & 31) << shift;
        if ((digit & 32) == 0)
        {
            value = (result & 1) ? -(result >> 1) : (result >> 1);
            return true;
        }
        shift += 5;
        if (shift > 30)
        {
            return false;
        }
    }
    return false;
}

std::filesystem::path ResolveSource(const std::string &source, const std::string &source_root, const std::filesystem::path &map_folder)
{
    std::string text = source_root.empty() ? source : source_root + (source_root.back() == '/' ? "" : "/") + source;
    if (text.rfind("file://", 0) == 0)
    {
        text = text.substr(7);
        // file:////home/... keeps one slash too many
        while (text.size() > 1 && text[0] == '/' && text[1] == '/')
        {
            text = text.substr(1);
        }
    }
    const std::filesystem::path path(text);
    return (path.is_absolute() ? path : map_folder / path).lexically_normal();
}

std::optional<SourceMap> LoadSourceMap(const std::filesystem::path &map_path, const std::filesystem::file_time_type modified)
{
    std::ifstream stream(map_path);
    if (!stream)
    {
        return std::nullopt;
    }
    const nlohmann::json json = nlohmann::json::parse(stream, nullptr, false);
    if (!json.is_object() || json.value("version", 0) != 3 || !json.contains("mappings") || !json["mappings"].is_string() ||
        !json.contains("sources") || !json["sources"].is_array())
    {
        return std::nullopt;
    }
    SourceMap map;
    map.modified = modified;
    const std::string source_root = json.value("sourceRoot", std::string{});
    for (const auto &source : json["sources"])
    {
        map.sources.push_back(source.is_string() ? ResolveSource(source.get<std::string>(), source_root, map_path.parent_path()) : std::filesystem::path{});
    }
    const std::string mappings = json["mappings"].get<std::string>();
    map.lines.emplace_back();
    Int32 source = 0;
    Int32 line = 0;
    Int32 column = 0;
    Int32 name = 0;
    Int32 generated_column = 0;
    size_t position = 0;
    while (position < mappings.size())
    {
        const Char c = mappings[position];
        if (c == ';')
        {
            map.lines.emplace_back();
            generated_column = 0;
            ++position;
            continue;
        }
        if (c == ',')
        {
            ++position;
            continue;
        }
        Int32 fields[5]{};
        Int32 count = 0;
        while (position < mappings.size() && mappings[position] != ',' && mappings[position] != ';' && count < 5)
        {
            if (!ReadVlq(mappings, position, fields[count++]))
            {
                return std::nullopt;
            }
        }
        generated_column += fields[0];
        Segment segment;
        segment.generatedColumn = generated_column;
        if (count >= 4)
        {
            source += fields[1];
            line += fields[2];
            column += fields[3];
            segment.source = source;
            segment.line = line;
        }
        if (count >= 5)
        {
            name += fields[4];
        }
        map.lines.back().push_back(segment);
    }
    return map;
}
} // namespace

std::optional<SourceLocation> MapScriptLocation(const std::filesystem::path &script, const Int32 line, const Int32 column)
{
    static std::map<std::filesystem::path, SourceMap> cache;
    std::filesystem::path map_path = script;
    map_path += ".map";
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(map_path, error);
    if (error)
    {
        return std::nullopt;
    }
    auto it = cache.find(map_path);
    if (it == cache.end() || it->second.modified != modified)
    {
        auto loaded = LoadSourceMap(map_path, modified);
        if (!loaded)
        {
            return std::nullopt;
        }
        it = cache.insert_or_assign(map_path, std::move(*loaded)).first;
    }
    const SourceMap &map = it->second;
    if (line < 1 || static_cast<size_t>(line) > map.lines.size())
    {
        return std::nullopt;
    }
    // The last segment at or before the column; the line's first when the column comes before all
    const auto &segments = map.lines[static_cast<size_t>(line - 1)];
    const Segment *found = nullptr;
    for (const auto &segment : segments)
    {
        if (segment.source < 0)
        {
            continue;
        }
        if (segment.generatedColumn <= column - 1 || !found)
        {
            found = &segment;
        }
        if (segment.generatedColumn > column - 1)
        {
            break;
        }
    }
    if (!found || static_cast<size_t>(found->source) >= map.sources.size() || map.sources[static_cast<size_t>(found->source)].empty())
    {
        return std::nullopt;
    }
    return SourceLocation{map.sources[static_cast<size_t>(found->source)], found->line + 1};
}
} // namespace editor
