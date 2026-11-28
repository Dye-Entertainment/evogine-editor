#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <imgui.h>
#include <string>
#include <unordered_map>
#include "compiled/warning_on.h"

namespace editor
{
struct PreviewTexture
{
    ImTextureID id{};
    Int32 width{0};
    Int32 height{0};
};

// Image files uploaded as OpenGL textures for drawing with ImGui. Files are re-read when they
// change on disk (checked at most once per second per file).
class TextureCache
{
  public:
    // nullptr when the file is missing or not a readable image
    const PreviewTexture *Get(const std::filesystem::path &path, const Double now);

  private:
    struct Entry
    {
        PreviewTexture texture;
        UInt32 glTexture{0};
        std::filesystem::file_time_type writeTime{};
        Double lastCheck{-1.0};
        Bool valid{false};
    };

    void Load(const std::filesystem::path &path, Entry &entry);

    std::unordered_map<std::string, Entry> entries;
};
} // namespace editor
