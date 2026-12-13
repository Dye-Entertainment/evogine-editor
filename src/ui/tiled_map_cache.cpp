#include "tiled_map_cache.h"
#include "utils/logger.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Double RECHECK_SECONDS = 1.0;

nlohmann::json ReadJson(const std::filesystem::path &path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return nlohmann::json::value_t::discarded;
    }
    std::stringstream text;
    text << file.rdbuf();
    return nlohmann::json::parse(text.str(), nullptr, false);
}

Int32 GetInt(const nlohmann::json &data, const Char *name, const Int32 fallback)
{
    const auto it = data.find(name);
    return it != data.end() && it->is_number_integer() ? it->get<Int32>() : fallback;
}

Float GetFloat(const nlohmann::json &data, const Char *name)
{
    const auto it = data.find(name);
    return it != data.end() && it->is_number() ? it->get<Float>() : 0.0f;
}

std::string GetString(const nlohmann::json &data, const Char *name)
{
    const auto it = data.find(name);
    return it != data.end() && it->is_string() ? it->get<std::string>() : std::string();
}

void ReadObjects(const nlohmann::json &layer, std::vector<PreviewMapObject> &objects)
{
    const auto list = layer.find("objects");
    if (list == layer.end() || !list->is_array())
    {
        return;
    }
    for (const auto &data : *list)
    {
        if (!data.is_object() || !data.value("visible", true))
        {
            continue;
        }
        PreviewMapObject object;
        object.x = GetFloat(data, "x");
        object.y = GetFloat(data, "y");
        object.width = GetFloat(data, "width");
        object.height = GetFloat(data, "height");
        object.rotation = GetFloat(data, "rotation");
        object.label = GetString(data, "name");
        if (object.label.empty())
        {
            object.label = GetString(data, "type");
        }
        if (object.label.empty())
        {
            object.label = GetString(data, "class");
        }
        const auto read_points = [&](const Char *name)
        {
            const auto points = data.find(name);
            if (points == data.end() || !points->is_array())
            {
                return false;
            }
            for (const auto &point : *points)
            {
                if (point.is_object())
                {
                    object.points.emplace_back(GetFloat(point, "x"), GetFloat(point, "y"));
                }
            }
            return true;
        };
        if (read_points("polygon"))
        {
            object.shape = PreviewMapObjectShape::POLYGON;
        }
        else if (read_points("polyline"))
        {
            object.shape = PreviewMapObjectShape::POLYLINE;
        }
        else if (data.value("point", false))
        {
            object.shape = PreviewMapObjectShape::POINT;
        }
        else if (data.value("ellipse", false))
        {
            object.shape = PreviewMapObjectShape::ELLIPSE;
        }
        else if (data.contains("gid"))
        {
            // Tile objects sit on their bottom-left corner
            object.y -= object.height;
        }
        objects.push_back(std::move(object));
    }
}

void ReadLayers(const nlohmann::json &layers, const size_t cells, PreviewTiledMap &map)
{
    for (const auto &layer : layers)
    {
        if (!layer.is_object() || !layer.value("visible", true))
        {
            continue;
        }
        const std::string type = layer.value("type", std::string());
        if (type == "objectgroup")
        {
            ReadObjects(layer, map.objects);
            continue;
        }
        if (type == "group")
        {
            if (const auto children = layer.find("layers"); children != layer.end() && children->is_array())
            {
                ReadLayers(*children, cells, map);
            }
            continue;
        }
        const auto tiles = layer.find("data");
        if (type != "tilelayer" || tiles == layer.end() || !tiles->is_array())
        {
            continue;
        }
        std::vector<UInt32> gids(cells, 0);
        for (size_t index = 0; index < cells && index < tiles->size(); ++index)
        {
            if ((*tiles)[index].is_number_unsigned())
            {
                gids[index] = (*tiles)[index].get<UInt32>();
            }
        }
        map.layers.push_back(std::move(gids));
    }
}

Bool ReadTileset(const nlohmann::json &data, const std::filesystem::path &directory, PreviewTileset &tileset)
{
    const auto image = data.find("image");
    if (image == data.end() || !image->is_string())
    {
        return false;
    }
    tileset.image = directory / image->get<std::string>();
    tileset.tileWidth = std::max(1, GetInt(data, "tilewidth", 16));
    tileset.tileHeight = std::max(1, GetInt(data, "tileheight", 16));
    tileset.imageWidth = GetInt(data, "imagewidth", 0);
    tileset.imageHeight = GetInt(data, "imageheight", 0);
    tileset.margin = GetInt(data, "margin", 0);
    tileset.spacing = GetInt(data, "spacing", 0);
    tileset.columns = std::max(1, GetInt(data, "columns", 1));
    return tileset.imageWidth > 0 && tileset.imageHeight > 0;
}

Bool LoadMap(const std::filesystem::path &path, PreviewTiledMap &map)
{
    const nlohmann::json data = ReadJson(path);
    if (data.is_discarded() || !data.is_object() || data.value("type", std::string()) != "map")
    {
        return false;
    }
    map = {};
    map.width = GetInt(data, "width", 0);
    map.height = GetInt(data, "height", 0);
    map.tileWidth = std::max(1, GetInt(data, "tilewidth", 16));
    map.tileHeight = std::max(1, GetInt(data, "tileheight", 16));
    const size_t cells = static_cast<size_t>(std::max(0, map.width) * std::max(0, map.height));

    if (const auto tilesets = data.find("tilesets"); tilesets != data.end() && tilesets->is_array())
    {
        for (const auto &entry : *tilesets)
        {
            PreviewTileset tileset;
            tileset.firstGid = static_cast<UInt32>(std::max(1, GetInt(entry, "firstgid", 1)));
            Bool read = false;
            if (const auto source = entry.find("source"); source != entry.end() && source->is_string())
            {
                const auto tileset_path = path.parent_path() / source->get<std::string>();
                const nlohmann::json external = ReadJson(tileset_path);
                read = !external.is_discarded() && ReadTileset(external, tileset_path.parent_path(), tileset);
            }
            else
            {
                read = ReadTileset(entry, path.parent_path(), tileset);
            }
            if (!read)
            {
                LOGWARNING("Tiled map %s: unsupported tileset", path.string().c_str());
                continue;
            }
            map.tilesets.push_back(std::move(tileset));
        }
    }
    std::sort(map.tilesets.begin(), map.tilesets.end(), [](const PreviewTileset &a, const PreviewTileset &b) { return a.firstGid < b.firstGid; });

    if (const auto layers = data.find("layers"); layers != data.end() && layers->is_array())
    {
        ReadLayers(*layers, cells, map);
    }
    return cells > 0 && !map.tilesets.empty();
}
} // namespace

const PreviewTiledMap *TiledMapCache::Get(const std::filesystem::path &path, const Double now)
{
    auto &entry = entries[path.lexically_normal().string()];
    if (entry.lastCheck < 0.0 || now - entry.lastCheck >= RECHECK_SECONDS)
    {
        entry.lastCheck = now;
        std::error_code error_code;
        const auto write_time = std::filesystem::last_write_time(path, error_code);
        if (error_code)
        {
            entry.loaded = false;
            entry.valid = false;
        }
        else if (!entry.loaded || write_time != entry.writeTime)
        {
            entry.loaded = true;
            entry.writeTime = write_time;
            entry.valid = LoadMap(path, entry.map);
        }
    }
    return entry.valid ? &entry.map : nullptr;
}
} // namespace editor
