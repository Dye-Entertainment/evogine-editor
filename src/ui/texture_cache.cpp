#include "texture_cache.h"

#include "compiled/warning_off.h"
#include <glad/glad.h>
#include <stb_image.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Double RECHECK_SECONDS = 1.0;
}

const PreviewTexture *TextureCache::Get(const std::filesystem::path &path, const Double now)
{
    auto &entry = entries[path.lexically_normal().string()];
    if (entry.lastCheck < 0.0 || now - entry.lastCheck >= RECHECK_SECONDS)
    {
        entry.lastCheck = now;
        std::error_code error_code;
        const auto write_time = std::filesystem::last_write_time(path, error_code);
        if (error_code)
        {
            entry.valid = false;
        }
        else if (!entry.valid || write_time != entry.writeTime)
        {
            entry.writeTime = write_time;
            Load(path, entry);
        }
    }
    return entry.valid ? &entry.texture : nullptr;
}

void TextureCache::Load(const std::filesystem::path &path, Entry &entry)
{
    Int32 width = 0;
    Int32 height = 0;
    Int32 channels = 0;
    stbi_uc *pixels = stbi_load(path.string().c_str(), &width, &height, &channels, 4);
    if (!pixels)
    {
        entry.valid = false;
        return;
    }

    GLint previous_texture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
    if (entry.glTexture == 0)
    {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        entry.glTexture = texture;
    }
    glBindTexture(GL_TEXTURE_2D, entry.glTexture);
    // Nearest filtering keeps pixel art crisp when zoomed in
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_texture));
    stbi_image_free(pixels);

    entry.texture.id = static_cast<ImTextureID>(entry.glTexture);
    entry.texture.width = width;
    entry.texture.height = height;
    entry.valid = true;
}
} // namespace editor
