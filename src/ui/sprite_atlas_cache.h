#pragma once
#include "platform/types.h"
#include "resource/sprite_atlas.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <string>
#include <unordered_map>
#include "compiled/warning_on.h"

namespace editor
{
struct PreviewSpriteAtlas
{
    resource::SpriteAtlas atlas;
    std::filesystem::path image;
};

// Sprite Slicer atlas files, re-read when they change on disk (checked at most once per second)
class SpriteAtlasCache
{
  public:
    // nullptr when the file is missing or not a valid atlas
    const PreviewSpriteAtlas *Get(const std::filesystem::path &path, const Double now);

  private:
    struct Entry
    {
        PreviewSpriteAtlas atlas;
        std::filesystem::file_time_type writeTime{};
        Double lastCheck{-1.0};
        Bool loaded{false};
        Bool valid{false};
    };

    std::unordered_map<std::string, Entry> entries;
};
} // namespace editor
