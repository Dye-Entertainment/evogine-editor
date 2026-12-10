#include "sprite_atlas_cache.h"
#include "nlohmannjson/resource/readers/sprite_atlas/sprite_atlas_json.h"
#include "utils/logger.h"

#include "compiled/warning_off.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Double RECHECK_SECONDS = 1.0;

Bool LoadAtlas(const std::filesystem::path &path, PreviewSpriteAtlas &preview)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        return false;
    }
    std::stringstream text;
    text << file.rdbuf();
    const auto data = nlohmann::json::parse(text.str(), nullptr, false);
    if (data.is_discarded() || !resource::nlohmannjson::IsSpriteAtlasJson(data))
    {
        return false;
    }
    std::string error;
    preview.atlas = {};
    if (!resource::nlohmannjson::ParseSpriteAtlas(data, preview.atlas, error))
    {
        LOGWARNING("Sprite atlas %s: %s", path.string().c_str(), error.c_str());
        return false;
    }
    const auto image = resource::nlohmannjson::GetSpriteAtlasImagePath(data);
    if (!image)
    {
        return false;
    }
    std::string image_path = *image;
    if (const auto mount = image_path.find("://"); mount != std::string::npos)
    {
        image_path = image_path.substr(mount + 3);
    }
    preview.image = path.parent_path() / image_path;
    return true;
}
} // namespace

const PreviewSpriteAtlas *SpriteAtlasCache::Get(const std::filesystem::path &path, const Double now)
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
            entry.valid = LoadAtlas(path, entry.atlas);
        }
    }
    return entry.valid ? &entry.atlas : nullptr;
}
} // namespace editor
