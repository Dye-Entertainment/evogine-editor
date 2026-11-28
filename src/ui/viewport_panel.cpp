#include "viewport_panel.h"
#include "sprite_atlas_cache.h"
#include "texture_cache.h"
#include "tiled_map_cache.h"
#include "ui_state.h"
#include "platform/host_platform.h"
#include "resource/sprite_atlas_utils.h"
#include "scene/editor_scene_utils.h"
#include "scene/transform_utils.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <imgui.h>
#include <limits>
#include <optional>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Float MARKER_RADIUS = 5.0f;
constexpr Float PICK_RADIUS = 9.0f;
constexpr Float HANDLE_LENGTH = 48.0f;
constexpr Float MIN_ZOOM = 0.01f;
constexpr Float MAX_ZOOM = 4096.0f;

const ImU32 BACKGROUND_COLOR = IM_COL32(30, 31, 34, 255);
const ImU32 GRID_MINOR_COLOR = IM_COL32(255, 255, 255, 14);
const ImU32 GRID_MAJOR_COLOR = IM_COL32(255, 255, 255, 32);
const ImU32 AXIS_X_COLOR = IM_COL32(220, 80, 80, 200);
const ImU32 AXIS_Y_COLOR = IM_COL32(90, 200, 90, 200);
const ImU32 ENTITY_COLOR = IM_COL32(200, 205, 215, 255);
const ImU32 SELECTED_COLOR = IM_COL32(255, 170, 40, 255);
const ImU32 SHAPE_COLOR = IM_COL32(90, 170, 255, 170);
const ImU32 LABEL_COLOR = IM_COL32(220, 220, 220, 200);
const ImU32 MISSING_TEXTURE_COLOR = IM_COL32(255, 0, 255, 110);

struct ViewTransform
{
    ImVec2 origin;
    ImVec2 size;
    Float centerX;
    Float centerY;
    Float zoom;

    ImVec2 ToScreen(const Float x, const Float y) const
    {
        return {origin.x + size.x * 0.5f + (x - centerX) * zoom, origin.y + size.y * 0.5f - (y - centerY) * zoom};
    }

    ImVec2 ToWorld(const ImVec2 &screen) const
    {
        return {(screen.x - origin.x - size.x * 0.5f) / zoom + centerX, -(screen.y - origin.y - size.y * 0.5f) / zoom + centerY};
    }
};

struct ShapeOutline
{
    std::vector<ImVec2> polygon;
    std::optional<std::pair<ImVec2, Float>> circle;
    Bool isSprite{false};
};

// A component with a 'texture' string property, drawn as a textured quad
struct SpriteQuad
{
    std::array<ImVec2, 4> corners; // bottom-left, bottom-right, top-right, top-left
    std::array<ImVec2, 4> uvs{ImVec2(0.0f, 1.0f), ImVec2(1.0f, 1.0f), ImVec2(1.0f, 0.0f), ImVec2(0.0f, 0.0f)};
    std::filesystem::path texture;
    ImU32 tint{IM_COL32_WHITE};
    Int32 layer{0};
};

struct DrawnEntity
{
    EntityId id{NO_ENTITY};
    SpatialTransform world;
    ImVec2 screen;
    std::vector<ShapeOutline> shapes;
    std::vector<SpriteQuad> sprites;
};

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

// Tile quads draw below every sprite, in layer order
constexpr Int32 TILE_LAYER_BASE = std::numeric_limits<Int32>::min();
constexpr UInt32 TILED_GID_MASK = 0x1FFFFFFFu;

template <typename T> std::optional<T> ReadFieldValue(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const FieldKind kind)
{
    const auto *field = FindField(component_template, name);
    if (!field || field->type.kind != kind || field->arrayCount != 1 || field->offset + sizeof(T) > component.data.size())
    {
        return std::nullopt;
    }
    T value{};
    std::memcpy(&value, component.data.data() + field->offset, sizeof(T));
    return value;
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

// Texture paths are relative to the scene file (or the work directory for an unsaved scene); a
// mount prefix such as game:// is treated as the scene's directory
std::filesystem::path ResolveTexturePath(const EditorState &state, const std::string &texture)
{
    const auto mount = texture.find("://");
    const std::filesystem::path path(mount == std::string::npos ? texture : texture.substr(mount + 3));
    if (path.is_absolute())
    {
        return path;
    }
    const auto base = state.scenePath.empty() ? host::GetWorkDirectory() : state.scenePath.parent_path();
    return base / path;
}

ImU32 ToColor(const std::array<Float, 4> &color)
{
    const auto channel = [](const Float value) { return static_cast<Int32>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return IM_COL32(channel(color[0]), channel(color[1]), channel(color[2]), channel(color[3]));
}

// The entity's SpriteAnimator (any component with an 'animation' text property) picks the frame
std::optional<UInt32> GetAnimatedSpriteIndex(const EditorState &state, const EditorEntity &entity, const resource::SpriteAtlas &atlas)
{
    for (const auto &component : entity.components)
    {
        const auto *component_template = state.registry.Find(component.templateName);
        if (!component_template || component.templateMissing || component.data.size() != component_template->size)
        {
            continue;
        }
        const auto animation_name = ReadTextField(component, *component_template, "animation");
        if (!animation_name)
        {
            continue;
        }
        const auto animation_index = resource::FindAnimationIndex(atlas, *animation_name);
        if (!animation_index)
        {
            return std::nullopt;
        }
        const auto &animation = atlas.animations[*animation_index];
        const Bool playing = ReadFieldValue<Bool>(component, *component_template, "playing", FieldKind::BOOL).value_or(true);
        const Float speed = ReadFieldValue<Float>(component, *component_template, "speed", FieldKind::FLOAT).value_or(1.0f);
        const Float time = playing ? static_cast<Float>(state.time) * speed : ReadFieldValue<Float>(component, *component_template, "time", FieldKind::FLOAT).value_or(0.0f);
        const UInt32 frame = resource::GetAnimationFrameIndex(animation, time);
        if (frame >= animation.frames.size())
        {
            return std::nullopt;
        }
        return animation.frames[frame].spriteIndex;
    }
    return std::nullopt;
}

// A component with an 'atlas' text property (the engine's Sprite) draws one sprite of a Sprite
// Slicer atlas, named by its 'sprite' property or chosen by the entity's animation
std::optional<SpriteQuad> CollectAtlasSprite(const EditorState &state, const EditorEntity &entity, const ComponentInstance &component, const ComponentTemplate &component_template, const SpatialTransform &world, const Float center_x, const Float center_y, const ViewTransform &view)
{
    const auto atlas_path = ReadTextField(component, component_template, "atlas");
    if (!atlas_path || atlas_path->empty())
    {
        return std::nullopt;
    }
    const auto *preview = GetSpriteAtlasCache().Get(ResolveTexturePath(state, *atlas_path), state.time);
    if (!preview)
    {
        return std::nullopt;
    }
    const resource::SpriteAtlas &atlas = preview->atlas;
    std::optional<UInt32> sprite_index = GetAnimatedSpriteIndex(state, entity, atlas);
    if (!sprite_index)
    {
        sprite_index = resource::FindSpriteIndex(atlas, ReadTextField(component, component_template, "sprite").value_or(""));
    }
    if (!sprite_index)
    {
        return std::nullopt;
    }

    const Float pixels_per_unit = ReadFieldValue<Float>(component, component_template, "pixelsPerUnit", FieldKind::FLOAT).value_or(1.0f);
    const Bool flip_x = ReadFieldValue<Bool>(component, component_template, "flipX", FieldKind::BOOL).value_or(false);
    const Bool flip_y = ReadFieldValue<Bool>(component, component_template, "flipY", FieldKind::BOOL).value_or(false);
    const resource::SpriteQuad quad = resource::GetSpriteQuad(atlas, atlas.sprites[*sprite_index], pixels_per_unit, flip_x, flip_y);

    SpriteQuad sprite;
    const Float corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (size_t index = 0; index < 4; ++index)
    {
        const Float u = corners[index][0];
        const Float v = corners[index][1];
        const Vector3 local{quad.positionRect.x + (quad.positionRect.z - quad.positionRect.x) * u, quad.positionRect.y + (quad.positionRect.w - quad.positionRect.y) * v, 0.0f};
        const Vector3 rotated = Rotate(world.rotation, local);
        sprite.corners[index] = view.ToScreen(center_x + rotated.x, center_y + rotated.y);

        const Float source_x = flip_x ? 1.0f - u : u;
        const Float source_y = flip_y ? 1.0f - v : v;
        const Float stored_x = quad.rotated ? source_y : source_x;
        const Float stored_y = quad.rotated ? source_x : 1.0f - source_y;
        sprite.uvs[index] = ImVec2(quad.atlasRect.x + stored_x * quad.atlasRect.z, quad.atlasRect.y + stored_y * quad.atlasRect.w);
    }
    sprite.texture = preview->image;
    if (const auto tint = ReadFieldValue<std::array<Float, 4>>(component, component_template, "tint", FieldKind::FVEC4))
    {
        sprite.tint = ToColor(*tint);
    }
    return sprite;
}

// A component with a 'tilemap' text property draws that Tiled map with its top-left corner on the
// entity, one world unit per map pixel and y up
void CollectTilemap(const EditorState &state, const ComponentInstance &component, const ComponentTemplate &component_template, const SpatialTransform &world, const ViewTransform &view, DrawnEntity &item)
{
    const auto tilemap = ReadTextField(component, component_template, "tilemap");
    if (!tilemap || tilemap->empty())
    {
        return;
    }
    const auto *map = GetTiledMapCache().Get(ResolveTexturePath(state, *tilemap), state.time);
    if (!map)
    {
        return;
    }
    for (size_t layer = 0; layer < map->layers.size(); ++layer)
    {
        const auto &gids = map->layers[layer];
        for (Int32 ty = 0; ty < map->height; ++ty)
        {
            for (Int32 tx = 0; tx < map->width; ++tx)
            {
                const UInt32 gid = gids[static_cast<size_t>(ty * map->width + tx)] & TILED_GID_MASK;
                if (gid == 0)
                {
                    continue;
                }
                const PreviewTileset *tileset = nullptr;
                for (const auto &candidate : map->tilesets)
                {
                    if (candidate.firstGid <= gid)
                    {
                        tileset = &candidate;
                    }
                }
                if (!tileset)
                {
                    continue;
                }
                const UInt32 local = gid - tileset->firstGid;
                const auto column = static_cast<Float>(local % static_cast<UInt32>(tileset->columns));
                const auto row = static_cast<Float>(local / static_cast<UInt32>(tileset->columns));
                const Float source_x = static_cast<Float>(tileset->margin) + column * static_cast<Float>(tileset->tileWidth + tileset->spacing);
                const Float source_y = static_cast<Float>(tileset->margin) + row * static_cast<Float>(tileset->tileHeight + tileset->spacing);
                const Float u0 = source_x / static_cast<Float>(tileset->imageWidth);
                const Float v0 = source_y / static_cast<Float>(tileset->imageHeight);
                const Float u1 = (source_x + static_cast<Float>(tileset->tileWidth)) / static_cast<Float>(tileset->imageWidth);
                const Float v1 = (source_y + static_cast<Float>(tileset->tileHeight)) / static_cast<Float>(tileset->imageHeight);

                // Tiles taller than the map grid hang upwards from the cell's bottom edge, as in Tiled
                const Float left = static_cast<Float>(tx * map->tileWidth);
                const Float bottom = -static_cast<Float>((ty + 1) * map->tileHeight);
                const Float right = left + static_cast<Float>(tileset->tileWidth);
                const Float top = bottom + static_cast<Float>(tileset->tileHeight);
                SpriteQuad quad;
                const Float corners[4][2] = {{left, bottom}, {right, bottom}, {right, top}, {left, top}};
                for (size_t index = 0; index < 4; ++index)
                {
                    const Vector3 rotated = Rotate(world.rotation, Vector3{corners[index][0], corners[index][1], 0.0f});
                    quad.corners[index] = view.ToScreen(world.position.x + rotated.x, world.position.y + rotated.y);
                }
                quad.uvs = {ImVec2(u0, v1), ImVec2(u1, v1), ImVec2(u1, v0), ImVec2(u0, v0)};
                quad.texture = tileset->image;
                quad.layer = TILE_LAYER_BASE + static_cast<Int32>(layer);
                item.sprites.push_back(std::move(quad));
            }
        }
    }
}

void CollectShapes(const EditorState &state, const EditorEntity &entity, const SpatialTransform &world, const ViewTransform &view, DrawnEntity &item)
{
    std::vector<ShapeOutline> &shapes = item.shapes;
    for (const auto &component : entity.components)
    {
        const auto *component_template = state.registry.Find(component.templateName);
        if (!component_template || component.templateMissing || component.data.size() != component_template->size)
        {
            continue;
        }
        Vector3 offset;
        if (const auto center = ReadFieldValue<std::array<Float, 2>>(component, *component_template, "center", FieldKind::FVEC2))
        {
            offset = {(*center)[0], (*center)[1], 0.0f};
        }
        else if (const auto offset3 = ReadFieldValue<Vector3>(component, *component_template, "offset", FieldKind::FVEC3))
        {
            offset = *offset3;
        }
        else if (const auto offset2 = ReadFieldValue<std::array<Float, 2>>(component, *component_template, "offset", FieldKind::FVEC2))
        {
            offset = {(*offset2)[0], (*offset2)[1], 0.0f};
        }
        const Vector3 rotated_offset = Rotate(world.rotation, offset);
        const Float center_x = world.position.x + rotated_offset.x;
        const Float center_y = world.position.y + rotated_offset.y;

        std::optional<std::array<Float, 2>> half_extents = ReadFieldValue<std::array<Float, 2>>(component, *component_template, "halfExtents", FieldKind::FVEC2);
        if (!half_extents)
        {
            if (const auto extents3 = ReadFieldValue<Vector3>(component, *component_template, "halfExtents", FieldKind::FVEC3))
            {
                half_extents = std::array<Float, 2>{extents3->x, extents3->y};
            }
        }
        CollectTilemap(state, component, *component_template, world, view, item);
        if (auto atlas_sprite = CollectAtlasSprite(state, entity, component, *component_template, world, center_x, center_y, view))
        {
            ShapeOutline shape;
            shape.polygon.assign(atlas_sprite->corners.begin(), atlas_sprite->corners.end());
            shape.isSprite = true;
            shapes.push_back(std::move(shape));
            item.sprites.push_back(std::move(*atlas_sprite));
            continue;
        }
        const auto texture = ReadTextField(component, *component_template, "texture");
        if (texture && !texture->empty())
        {
            const std::array<Float, 2> sprite_extents = half_extents.value_or(std::array<Float, 2>{0.5f, 0.5f});
            SpriteQuad sprite;
            const Float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (size_t index = 0; index < 4; ++index)
            {
                const Vector3 local{corners[index][0] * sprite_extents[0], corners[index][1] * sprite_extents[1], 0.0f};
                const Vector3 rotated = Rotate(world.rotation, local);
                sprite.corners[index] = view.ToScreen(center_x + rotated.x, center_y + rotated.y);
            }
            sprite.texture = ResolveTexturePath(state, *texture);
            if (const auto tint = ReadFieldValue<std::array<Float, 4>>(component, *component_template, "tint", FieldKind::FVEC4))
            {
                sprite.tint = ToColor(*tint);
            }
            if (const auto layer = ReadFieldValue<Int32>(component, *component_template, "layer", FieldKind::INT32))
            {
                sprite.layer = *layer;
            }
            if (ReadFieldValue<Bool>(component, *component_template, "flipX", FieldKind::BOOL).value_or(false))
            {
                std::swap(sprite.uvs[0], sprite.uvs[1]);
                std::swap(sprite.uvs[2], sprite.uvs[3]);
            }
            // The outline doubles as the pick area
            ShapeOutline shape;
            shape.polygon.assign(sprite.corners.begin(), sprite.corners.end());
            shape.isSprite = true;
            shapes.push_back(std::move(shape));
            item.sprites.push_back(std::move(sprite));
        }
        else if (half_extents)
        {
            ShapeOutline shape;
            const Float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (const auto &corner : corners)
            {
                const Vector3 local{corner[0] * (*half_extents)[0], corner[1] * (*half_extents)[1], 0.0f};
                const Vector3 rotated = Rotate(world.rotation, local);
                shape.polygon.push_back(view.ToScreen(center_x + rotated.x, center_y + rotated.y));
            }
            shapes.push_back(std::move(shape));
        }
        if (const auto radius = ReadFieldValue<Float>(component, *component_template, "radius", FieldKind::FLOAT))
        {
            ShapeOutline shape;
            shape.circle = std::make_pair(view.ToScreen(center_x, center_y), std::abs(*radius) * view.zoom);
            shapes.push_back(std::move(shape));
        }
    }
}

void DrawSprites(ImDrawList *draw_list, const EditorState &state, const std::vector<DrawnEntity> &drawn)
{
    std::vector<const SpriteQuad *> sprites;
    for (const auto &item : drawn)
    {
        for (const auto &sprite : item.sprites)
        {
            sprites.push_back(&sprite);
        }
    }
    // Lower layers first; within a layer, hierarchy order
    std::stable_sort(sprites.begin(), sprites.end(), [](const SpriteQuad *a, const SpriteQuad *b) { return a->layer < b->layer; });
    const std::filesystem::path *last_path = nullptr;
    const PreviewTexture *last_texture = nullptr;
    for (const auto *sprite : sprites)
    {
        // Tile layers draw hundreds of quads from one image
        const auto *texture = last_path && *last_path == sprite->texture ? last_texture : GetTextureCache().Get(sprite->texture, state.time);
        last_path = &sprite->texture;
        last_texture = texture;
        const auto &c = sprite->corners;
        if (!texture)
        {
            draw_list->AddQuadFilled(c[0], c[1], c[2], c[3], MISSING_TEXTURE_COLOR);
            continue;
        }
        const auto &uv = sprite->uvs;
        draw_list->AddImageQuad(ImTextureRef(texture->id), c[0], c[1], c[2], c[3], uv[0], uv[1], uv[2], uv[3], sprite->tint);
    }
}

Bool PointInPolygon(const std::vector<ImVec2> &polygon, const ImVec2 &point)
{
    Bool inside = false;
    for (size_t index = 0, previous = polygon.size() - 1; index < polygon.size(); previous = index++)
    {
        const ImVec2 &a = polygon[index];
        const ImVec2 &b = polygon[previous];
        if ((a.y > point.y) != (b.y > point.y) && point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)
        {
            inside = !inside;
        }
    }
    return inside;
}

Float DistanceSquared(const ImVec2 &a, const ImVec2 &b)
{
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

Float DistanceToSegment(const ImVec2 &point, const ImVec2 &a, const ImVec2 &b)
{
    const ImVec2 ab{b.x - a.x, b.y - a.y};
    const Float length_squared = ab.x * ab.x + ab.y * ab.y;
    const Float t = length_squared <= 0.0f ? 0.0f : std::clamp(((point.x - a.x) * ab.x + (point.y - a.y) * ab.y) / length_squared, 0.0f, 1.0f);
    return std::sqrt(DistanceSquared(point, ImVec2{a.x + ab.x * t, a.y + ab.y * t}));
}

void DrawGrid(ImDrawList *draw_list, const ViewTransform &view, const ViewportState &viewport)
{
    if (!viewport.showGrid)
    {
        return;
    }
    Float spacing = 1.0f;
    while (spacing * view.zoom < 16.0f)
    {
        spacing *= 10.0f;
    }
    while (spacing * view.zoom > 160.0f)
    {
        spacing /= 10.0f;
    }
    const ImVec2 min_world = view.ToWorld(view.origin);
    const ImVec2 max_world = view.ToWorld(ImVec2(view.origin.x + view.size.x, view.origin.y + view.size.y));
    const ImVec2 end{view.origin.x + view.size.x, view.origin.y + view.size.y};

    const auto first_x = static_cast<Int64>(std::floor(min_world.x / spacing));
    const auto last_x = static_cast<Int64>(std::ceil(max_world.x / spacing));
    for (Int64 index = first_x; index <= last_x; ++index)
    {
        const Float x = view.ToScreen(static_cast<Float>(index) * spacing, 0.0f).x;
        const ImU32 color = index == 0 ? AXIS_Y_COLOR : (index % 10 == 0 ? GRID_MAJOR_COLOR : GRID_MINOR_COLOR);
        draw_list->AddLine(ImVec2(x, view.origin.y), ImVec2(x, end.y), color);
    }
    const auto first_y = static_cast<Int64>(std::floor(max_world.y / spacing));
    const auto last_y = static_cast<Int64>(std::ceil(min_world.y / spacing));
    for (Int64 index = first_y; index <= last_y; ++index)
    {
        const Float y = view.ToScreen(0.0f, static_cast<Float>(index) * spacing).y;
        const ImU32 color = index == 0 ? AXIS_X_COLOR : (index % 10 == 0 ? GRID_MAJOR_COLOR : GRID_MINOR_COLOR);
        draw_list->AddLine(ImVec2(view.origin.x, y), ImVec2(end.x, y), color);
    }
}

void FrameBounds(ViewportState &viewport, const ImVec2 &size, Float min_x, Float min_y, Float max_x, Float max_y)
{
    viewport.centerX = (min_x + max_x) * 0.5f;
    viewport.centerY = (min_y + max_y) * 0.5f;
    const Float width = std::max(max_x - min_x, 1.0f);
    const Float height = std::max(max_y - min_y, 1.0f);
    viewport.zoom = std::clamp(std::min(size.x / width, size.y / height) * 0.8f, MIN_ZOOM, MAX_ZOOM);
}

void DrawToolbar(ViewportState &viewport)
{
    ImGui::Checkbox("Grid", &viewport.showGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Labels", &viewport.showLabels);
    ImGui::SameLine();
    ImGui::Checkbox("Shapes", &viewport.showShapes);
    ImGui::SameLine();
    ImGui::Checkbox("Sprites", &viewport.showSprites);
    ImGui::SameLine();
    if (ImGui::Button("Frame All"))
    {
        viewport.requestFrameAll = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Frame Selected"))
    {
        viewport.requestFrameSelection = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Left click: select    Left drag: move (drag the red/green handle to lock an axis)\nMiddle/right drag: pan    Wheel: zoom    F: frame selected    Home: frame all\nShows the X/Y plane of each entity's Transform, plus shapes from\n'halfExtents' and 'radius' properties, and sprites from 'texture' properties\n(path relative to the scene file, sized by 'halfExtents', with optional 'tint', 'layer' and 'flipX').\nSprite components draw a sprite of a Sprite Slicer atlas ('atlas', 'sprite', 'pixelsPerUnit',\n'tint', 'flipX', 'flipY'); a SpriteAnimator's 'animation' plays while 'playing' is set.");
    }
}
} // namespace

void DrawViewportPanel(EditorState &state, UiState &ui)
{
    if (!ui.showViewport)
    {
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
    const Bool visible = ImGui::Begin("Scene", &ui.showViewport);
    ImGui::PopStyleVar();
    if (!visible)
    {
        ImGui::End();
        return;
    }
    ViewportState &viewport = ui.viewport;
    DrawToolbar(viewport);

    const ImVec2 canvas_origin = ImGui::GetCursorScreenPos();
    const ImVec2 canvas_size{std::max(ImGui::GetContentRegionAvail().x, 50.0f), std::max(ImGui::GetContentRegionAvail().y, 50.0f)};
    ImGui::InvisibleButton("##canvas", canvas_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const Bool hovered = ImGui::IsItemHovered();
    const Bool active = ImGui::IsItemActive();
    ImGuiIO &io = ImGui::GetIO();

    std::vector<DrawnEntity> drawn;
    ViewTransform view{canvas_origin, canvas_size, viewport.centerX, viewport.centerY, viewport.zoom};

    const auto collect = [&]()
    {
        drawn.clear();
        for (const auto id : CollectPreOrder(state.scene))
        {
            const auto &entity = state.scene.entities.at(id);
            if (!HasTransform(entity, state.registry))
            {
                continue;
            }
            DrawnEntity item;
            item.id = id;
            item.world = ComputeWorldTransform(state.scene, state.registry, id);
            item.screen = view.ToScreen(item.world.position.x, item.world.position.y);
            CollectShapes(state, entity, item.world, view, item);
            drawn.push_back(std::move(item));
        }
    };
    collect();

    // The docked layout only has its final size after the first frames, so an initial request waits
    constexpr Int32 LAYOUT_SETTLE_FRAMES = 3;
    if ((viewport.requestFrameAll && ImGui::GetFrameCount() > LAYOUT_SETTLE_FRAMES) || (hovered && ImGui::IsKeyPressed(ImGuiKey_Home)))
    {
        viewport.requestFrameAll = false;
        if (!drawn.empty())
        {
            Float min_x = std::numeric_limits<Float>::max(), min_y = min_x;
            Float max_x = -min_x, max_y = -min_x;
            const auto include = [&](const Float x, const Float y)
            {
                min_x = std::min(min_x, x);
                max_x = std::max(max_x, x);
                min_y = std::min(min_y, y);
                max_y = std::max(max_y, y);
            };
            for (const auto &item : drawn)
            {
                include(item.world.position.x, item.world.position.y);
                for (const auto &sprite : item.sprites)
                {
                    for (const auto &corner : sprite.corners)
                    {
                        const ImVec2 world = view.ToWorld(corner);
                        include(world.x, world.y);
                    }
                }
            }
            FrameBounds(viewport, canvas_size, min_x - 1.0f, min_y - 1.0f, max_x + 1.0f, max_y + 1.0f);
        }
    }
    if (viewport.requestFrameSelection || (hovered && ImGui::IsKeyPressed(ImGuiKey_F)))
    {
        viewport.requestFrameSelection = false;
        for (const auto &item : drawn)
        {
            if (item.id == state.selection)
            {
                viewport.centerX = item.world.position.x;
                viewport.centerY = item.world.position.y;
            }
        }
    }

    if (hovered && io.MouseWheel != 0.0f)
    {
        const ImVec2 before = view.ToWorld(io.MousePos);
        viewport.zoom = std::clamp(viewport.zoom * std::pow(1.15f, io.MouseWheel), MIN_ZOOM, MAX_ZOOM);
        view.zoom = viewport.zoom;
        const ImVec2 after = view.ToWorld(io.MousePos);
        viewport.centerX += before.x - after.x;
        viewport.centerY += before.y - after.y;
    }
    if (active && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f)))
    {
        viewport.centerX -= io.MouseDelta.x / viewport.zoom;
        viewport.centerY += io.MouseDelta.y / viewport.zoom;
    }
    view.centerX = viewport.centerX;
    view.centerY = viewport.centerY;
    collect();

    const DrawnEntity *selected = nullptr;
    for (const auto &item : drawn)
    {
        if (item.id == state.selection)
        {
            selected = &item;
        }
    }
    const ImVec2 handle_x_end = selected ? ImVec2(selected->screen.x + HANDLE_LENGTH, selected->screen.y) : ImVec2();
    const ImVec2 handle_y_end = selected ? ImVec2(selected->screen.x, selected->screen.y - HANDLE_LENGTH) : ImVec2();
    const Bool has_selection = selected != nullptr;

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        Int32 axis = -1;
        EntityId picked = NO_ENTITY;
        if (selected && DistanceToSegment(io.MousePos, selected->screen, handle_x_end) < 5.0f && DistanceSquared(io.MousePos, selected->screen) > PICK_RADIUS * PICK_RADIUS)
        {
            axis = 0;
            picked = selected->id;
        }
        else if (selected && DistanceToSegment(io.MousePos, selected->screen, handle_y_end) < 5.0f && DistanceSquared(io.MousePos, selected->screen) > PICK_RADIUS * PICK_RADIUS)
        {
            axis = 1;
            picked = selected->id;
        }
        else
        {
            Float best_distance = PICK_RADIUS * PICK_RADIUS;
            for (const auto &item : drawn)
            {
                const Float distance = DistanceSquared(io.MousePos, item.screen);
                if (distance <= best_distance)
                {
                    best_distance = distance;
                    picked = item.id;
                }
            }
            if (picked == NO_ENTITY)
            {
                for (auto it = drawn.rbegin(); it != drawn.rend() && picked == NO_ENTITY; ++it)
                {
                    for (const auto &shape : it->shapes)
                    {
                        const Bool inside = shape.circle ? DistanceSquared(io.MousePos, shape.circle->first) <= shape.circle->second * shape.circle->second
                                                         : PointInPolygon(shape.polygon, io.MousePos);
                        if (inside)
                        {
                            picked = it->id;
                            break;
                        }
                    }
                }
            }
        }
        state.selection = picked;
        viewport.isDraggingEntity = picked != NO_ENTITY;
        viewport.dragAxis = axis;
        if (viewport.isDraggingEntity)
        {
            const auto world = ComputeWorldTransform(state.scene, state.registry, picked);
            viewport.dragStartWorldX = world.position.x;
            viewport.dragStartWorldY = world.position.y;
            viewport.dragStartMouseX = io.MousePos.x;
            viewport.dragStartMouseY = io.MousePos.y;
        }
    }

    if (viewport.isDraggingEntity && active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f))
    {
        auto *entity = FindEntity(state.scene, state.selection);
        if (entity)
        {
            Float target_x = viewport.dragStartWorldX + (io.MousePos.x - viewport.dragStartMouseX) / viewport.zoom;
            Float target_y = viewport.dragStartWorldY - (io.MousePos.y - viewport.dragStartMouseY) / viewport.zoom;
            if (io.KeyCtrl)
            {
                Float snap = 1.0f;
                while (snap * viewport.zoom < 16.0f)
                {
                    snap *= 10.0f;
                }
                target_x = std::round(target_x / snap) * snap;
                target_y = std::round(target_y / snap) * snap;
            }
            const auto parent_world = ComputeWorldTransform(state.scene, state.registry, entity->parent);
            const auto current_world = ComputeWorldTransform(state.scene, state.registry, entity->id);
            if (viewport.dragAxis == 0)
            {
                target_y = current_world.position.y;
            }
            else if (viewport.dragAxis == 1)
            {
                target_x = current_world.position.x;
            }
            const Vector3 delta{target_x - parent_world.position.x, target_y - parent_world.position.y, current_world.position.z - parent_world.position.z};
            Vector3 local = Rotate(Conjugate(parent_world.rotation), delta);
            local.x = parent_world.scale.x != 0.0f ? local.x / parent_world.scale.x : local.x;
            local.y = parent_world.scale.y != 0.0f ? local.y / parent_world.scale.y : local.y;
            local.z = parent_world.scale.z != 0.0f ? local.z / parent_world.scale.z : local.z;
            BeginContinuousEdit(state, "Move " + entity->name);
            if (WriteLocalPosition(*entity, state.registry, local))
            {
                MarkDirty(state);
            }
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        viewport.isDraggingEntity = false;
    }
    collect();

    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    const ImVec2 canvas_end{canvas_origin.x + canvas_size.x, canvas_origin.y + canvas_size.y};
    draw_list->PushClipRect(canvas_origin, canvas_end, true);
    draw_list->AddRectFilled(canvas_origin, canvas_end, BACKGROUND_COLOR);
    DrawGrid(draw_list, view, viewport);
    if (viewport.showSprites)
    {
        DrawSprites(draw_list, state, drawn);
    }

    for (const auto &item : drawn)
    {
        const Bool is_selected = item.id == state.selection;
        if (const auto *entity = FindEntity(state.scene, item.id); entity && entity->parent != NO_ENTITY)
        {
            for (const auto &parent : drawn)
            {
                if (parent.id == entity->parent)
                {
                    draw_list->AddLine(parent.screen, item.screen, IM_COL32(255, 255, 255, 40));
                }
            }
        }
        if (viewport.showShapes)
        {
            for (const auto &shape : item.shapes)
            {
                // Sprite bounds would clutter the view; outline them only when selected or hidden
                if (shape.isSprite && viewport.showSprites && !is_selected)
                {
                    continue;
                }
                const ImU32 color = is_selected ? SELECTED_COLOR : SHAPE_COLOR;
                if (shape.circle)
                {
                    draw_list->AddCircle(shape.circle->first, shape.circle->second, color, 0, 1.5f);
                }
                else
                {
                    draw_list->AddPolyline(shape.polygon.data(), static_cast<Int32>(shape.polygon.size()), color, ImDrawFlags_Closed, 1.5f);
                }
            }
        }
        draw_list->AddCircleFilled(item.screen, is_selected ? MARKER_RADIUS + 1.5f : MARKER_RADIUS, is_selected ? SELECTED_COLOR : ENTITY_COLOR);
        draw_list->AddCircle(item.screen, is_selected ? MARKER_RADIUS + 1.5f : MARKER_RADIUS, IM_COL32(0, 0, 0, 160));
        if (viewport.showLabels || is_selected)
        {
            const auto &entity = state.scene.entities.at(item.id);
            draw_list->AddText(ImVec2(item.screen.x + 8.0f, item.screen.y - 18.0f), is_selected ? SELECTED_COLOR : LABEL_COLOR, entity.name.c_str());
        }
    }

    if (has_selection)
    {
        for (const auto &item : drawn)
        {
            if (item.id != state.selection)
            {
                continue;
            }
            const ImVec2 x_end{item.screen.x + HANDLE_LENGTH, item.screen.y};
            const ImVec2 y_end{item.screen.x, item.screen.y - HANDLE_LENGTH};
            const Float x_thickness = viewport.dragAxis == 0 && viewport.isDraggingEntity ? 4.0f : 2.5f;
            const Float y_thickness = viewport.dragAxis == 1 && viewport.isDraggingEntity ? 4.0f : 2.5f;
            draw_list->AddLine(item.screen, x_end, AXIS_X_COLOR, x_thickness);
            draw_list->AddTriangleFilled(ImVec2(x_end.x + 8.0f, x_end.y), ImVec2(x_end.x, x_end.y - 5.0f), ImVec2(x_end.x, x_end.y + 5.0f), AXIS_X_COLOR);
            draw_list->AddLine(item.screen, y_end, AXIS_Y_COLOR, y_thickness);
            draw_list->AddTriangleFilled(ImVec2(y_end.x, y_end.y - 8.0f), ImVec2(y_end.x - 5.0f, y_end.y), ImVec2(y_end.x + 5.0f, y_end.y), AXIS_Y_COLOR);
        }
    }

    const ImVec2 mouse_world = view.ToWorld(io.MousePos);
    char overlay[160];
    if (hovered)
    {
        std::snprintf(overlay, sizeof(overlay), "zoom %.2f px/unit   cursor %.2f, %.2f   %zu drawn", viewport.zoom, mouse_world.x, mouse_world.y, drawn.size());
    }
    else
    {
        std::snprintf(overlay, sizeof(overlay), "zoom %.2f px/unit   %zu drawn", viewport.zoom, drawn.size());
    }
    draw_list->AddText(ImVec2(canvas_origin.x + 8.0f, canvas_end.y - 22.0f), IM_COL32(200, 200, 200, 160), overlay);
    if (drawn.empty())
    {
        const Char *hint = "Entities with a Transform component appear here";
        const ImVec2 text_size = ImGui::CalcTextSize(hint);
        draw_list->AddText(ImVec2(canvas_origin.x + (canvas_size.x - text_size.x) * 0.5f, canvas_origin.y + (canvas_size.y - text_size.y) * 0.5f), IM_COL32(200, 200, 200, 120), hint);
    }
    draw_list->PopClipRect();
    ImGui::End();
}
} // namespace editor
