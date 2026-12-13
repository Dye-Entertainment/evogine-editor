#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
struct PreviewTileset
{
    UInt32 firstGid{1};
    std::filesystem::path image;
    Int32 columns{1};
    Int32 tileWidth{16};
    Int32 tileHeight{16};
    Int32 imageWidth{0};
    Int32 imageHeight{0};
    Int32 margin{0};
    Int32 spacing{0};
};

enum class PreviewMapObjectShape : UInt8
{
    RECTANGLE,
    ELLIPSE,
    POINT,
    POLYGON,
    POLYLINE
};

// An object from an object layer (spawn points, doors, NPCs...), in map pixels (y down)
struct PreviewMapObject
{
    PreviewMapObjectShape shape{PreviewMapObjectShape::RECTANGLE};
    // The object's name, else its type (class)
    std::string label;
    Float x{0.0f};
    Float y{0.0f};
    Float width{0.0f};
    Float height{0.0f};
    Float rotation{0.0f}; // degrees, clockwise about (x, y)
    // Polygon and polyline points, relative to (x, y)
    std::vector<std::pair<Float, Float>> points;
};

struct PreviewTiledMap
{
    Int32 width{0};
    Int32 height{0};
    Int32 tileWidth{16};
    Int32 tileHeight{16};
    std::vector<std::vector<UInt32>> layers;
    std::vector<PreviewTileset> tilesets;
    std::vector<PreviewMapObject> objects;
};

// Tiled JSON maps (orthogonal, uncompressed tile layers, embedded or external JSON tilesets,
// object layers),
// re-read when the map file changes on disk (checked at most once per second)
class TiledMapCache
{
  public:
    // nullptr when the file is missing or not a supported map
    const PreviewTiledMap *Get(const std::filesystem::path &path, const Double now);

  private:
    struct Entry
    {
        PreviewTiledMap map;
        std::filesystem::file_time_type writeTime{};
        Double lastCheck{-1.0};
        Bool loaded{false};
        Bool valid{false};
    };

    std::unordered_map<std::string, Entry> entries;
};
} // namespace editor
