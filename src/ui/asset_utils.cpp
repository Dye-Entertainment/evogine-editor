#include "asset_utils.h"
#include "platform/host_platform.h"
#include "project/project.h"
#include "resource/sprite_atlas_utils.h"
#include "scene/editor_scene_utils.h"
#include "scene/transform_utils.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <cstring>
#include "compiled/warning_on.h"

namespace editor
{
TextureCache &GetTextureCache()
{
    static TextureCache cache;
    return cache;
}

SpriteAtlasCache &GetSpriteAtlasCache()
{
    static SpriteAtlasCache cache;
    return cache;
}

TiledMapCache &GetTiledMapCache()
{
    static TiledMapCache cache;
    return cache;
}

std::filesystem::path ResolveTexturePath(const EditorState &state, const std::string &texture)
{
    const auto base = state.scenePath.empty() ? host::GetWorkDirectory() : state.scenePath.parent_path();
    return ResolveAssetPath(state.project.get(), base, texture);
}

std::string MakeAssetReference(const EditorState &state, const std::filesystem::path &file)
{
    if (state.project)
    {
        if (auto mounted = ToAssetPath(*state.project, file))
        {
            return *mounted;
        }
    }
    const auto base = state.scenePath.empty() ? host::GetWorkDirectory() : state.scenePath.parent_path();
    return file.lexically_proximate(base).generic_string();
}

std::optional<std::string> ReadTextField(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name)
{
    const auto *field = FindField(component_template, name);
    if (!field || field->type.kind != FieldKind::CHAR || field->arrayCount <= 1 || field->offset + field->arrayCount > component.data.size())
    {
        return std::nullopt;
    }
    const auto *text = reinterpret_cast<const Char *>(component.data.data() + field->offset);
    return std::string(text, strnlen(text, field->arrayCount));
}

Bool WriteTextField(ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const std::string &text)
{
    const auto *field = FindField(component_template, name);
    if (!field || field->type.kind != FieldKind::CHAR || field->arrayCount <= 1 || field->offset + field->arrayCount > component.data.size() ||
        text.size() >= field->arrayCount)
    {
        return false;
    }
    Byte *data = component.data.data() + field->offset;
    std::memset(data, 0, field->arrayCount);
    std::memcpy(data, text.data(), text.size());
    component.orphanedValues.erase(field->name);
    return true;
}

AssetDrag MakeAssetDrag(const std::string &reference, const std::string &sprite, const std::string &animation)
{
    AssetDrag drag;
    std::strncpy(drag.reference, reference.c_str(), sizeof(drag.reference) - 1);
    std::strncpy(drag.sprite, sprite.c_str(), sizeof(drag.sprite) - 1);
    std::strncpy(drag.animation, animation.c_str(), sizeof(drag.animation) - 1);
    return drag;
}

Bool DrawAtlasSprite(const EditorState &state, const PreviewSpriteAtlas &atlas, const UInt32 sprite_index, const ImVec2 &box)
{
    const PreviewTexture *texture = GetTextureCache().Get(atlas.image, state.time);
    if (!texture || sprite_index >= atlas.atlas.sprites.size() || texture->width <= 0 || texture->height <= 0)
    {
        ImGui::Dummy(box);
        return false;
    }
    const auto &sprite = atlas.atlas.sprites[sprite_index];
    const Float width = static_cast<Float>(sprite.rotated ? sprite.height : sprite.width);
    const Float height = static_cast<Float>(sprite.rotated ? sprite.width : sprite.height);
    const Float scale = std::min(box.x / std::max(width, 1.0f), box.y / std::max(height, 1.0f));
    const ImVec2 size(width * scale, height * scale);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 top_left(origin.x + (box.x - size.x) * 0.5f, origin.y + (box.y - size.y) * 0.5f);
    const Float u0 = static_cast<Float>(sprite.x) / static_cast<Float>(texture->width);
    const Float v0 = static_cast<Float>(sprite.y) / static_cast<Float>(texture->height);
    const Float u1 = static_cast<Float>(sprite.x + sprite.width) / static_cast<Float>(texture->width);
    const Float v1 = static_cast<Float>(sprite.y + sprite.height) / static_cast<Float>(texture->height);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 bottom_right(top_left.x + size.x, top_left.y + size.y);
    if (sprite.rotated)
    {
        draw->AddImageQuad(
            texture->id, top_left, ImVec2(bottom_right.x, top_left.y), bottom_right, ImVec2(top_left.x, bottom_right.y), ImVec2(u0, v1),
            ImVec2(u0, v0), ImVec2(u1, v0), ImVec2(u1, v1)
        );
    }
    else
    {
        draw->AddImage(texture->id, top_left, bottom_right, ImVec2(u0, v0), ImVec2(u1, v1));
    }
    ImGui::Dummy(box);
    return true;
}

EntityId CreateSpriteEntity(EditorState &state, const AssetDrag &drag, const Float x, const Float y)
{
    const auto *transform = state.registry.Find(TRANSFORM_COMPONENT_NAME);
    const auto *sprite_template = state.registry.Find("Sprite");
    if (!transform || !sprite_template)
    {
        Log(state, LogLevel::WARNING, "Placing a sprite needs the Transform and Sprite templates");
        return NO_ENTITY;
    }
    const std::string sprite_name = drag.sprite;
    const std::string animation = drag.animation;
    std::string base = !animation.empty() ? animation : sprite_name;
    if (base.empty())
    {
        base = std::filesystem::path(drag.reference).stem().string();
    }
    if (!base.empty())
    {
        base[0] = static_cast<Char>(std::toupper(static_cast<unsigned char>(base[0])));
    }
    RecordUndo(state, "Place " + base);
    const EntityId id = CreateEntity(state.scene, MakeUniqueName(state.scene, base, NO_ENTITY), NO_ENTITY);
    EditorEntity &entity = *FindEntity(state.scene, id);
    AddComponent(entity, *transform);
    WriteLocalPosition(entity, state.registry, Vector3{x, y, 0.0f});
    ComponentInstance *sprite = AddComponent(entity, *sprite_template);
    WriteTextField(*sprite, *sprite_template, "atlas", drag.reference);
    WriteTextField(*sprite, *sprite_template, "sprite", sprite_name);
    if (!animation.empty())
    {
        if (const auto *animator_template = state.registry.Find("SpriteAnimator"))
        {
            ComponentInstance *animator = AddComponent(entity, *animator_template);
            WriteTextField(*animator, *animator_template, "animation", animation);
        }
    }
    state.selection = id;
    MarkDirty(state);
    return id;
}
} // namespace editor
