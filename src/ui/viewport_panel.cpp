#include "viewport_panel.h"
#include "asset_utils.h"
#include "sprite_atlas_cache.h"
#include "texture_cache.h"
#include "tiled_map_cache.h"
#include "ui_state.h"
#include "viewport_3d.h"
#include "platform/game_process.h"
#include "platform/host_platform.h"
#include "project/project.h"
#include "resource/sprite_atlas_utils.h"
#include "scene/editor_scene_utils.h"
#include "scene/prefab_utils.h"
#include "scene/transform_utils.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"
#include "templates/field_type_utils.h"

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
const ImU32 GIZMO_COLOR = IM_COL32(255, 220, 90, 150);
const ImU32 MAP_OBJECT_COLOR = IM_COL32(120, 200, 255, 200);
const ImU32 MAP_OBJECT_LABEL_COLOR = IM_COL32(170, 220, 255, 220);
constexpr Float PI = 3.14159265358979f;
constexpr Int32 ARC_SEGMENTS = 24;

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

// A Tiled object layer object, outlined over its map
struct MapObjectOverlay
{
    std::vector<ImVec2> outline;
    Bool closed{true};
    std::string label;
};

// A component with a 'text' property, drawn as text over the sprites
struct TextOverlay
{
    ImVec2 position;
    Float size;
    ImU32 color;
    std::string text;
};

struct DrawnEntity
{
    EntityId id{NO_ENTITY};
    SpatialTransform world;
    ImVec2 screen;
    std::vector<ShapeOutline> shapes;
    std::vector<SpriteQuad> sprites;
    std::vector<std::vector<ImVec2>> gizmos; // open polylines (joints, light cones), not pickable
    std::vector<MapObjectOverlay> mapObjects;
    std::vector<TextOverlay> texts;
};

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

// One stretch of a sliced or tiled sprite along an axis: slice coordinates (source pixels across
// the target size) mapped linearly onto source pixel coordinates (y up)
struct SliceSegment
{
    Float sliceStart;
    Float sliceEnd;
    Float sourceStart;
    Float sourceEnd;
};

// Mirrors SliceAxis in the engine's sprite.fs: borders keep their size (shrunk together when the
// target is smaller than both), the middle stretches (sliced) or repeats (tiled)
std::vector<SliceSegment> BuildSliceSegments(const Float target, const Float source, const Float low, const Float high, const Bool tiled)
{
    constexpr size_t MAX_TILES = 256;
    std::vector<SliceSegment> segments;
    const Float shrink = std::min(1.0f, target / std::max(low + high, 0.0001f));
    const Float target_low = low * shrink;
    const Float target_high = high * shrink;
    const auto add = [&segments](const Float slice_start, const Float slice_end, const Float source_start, const Float source_end)
    {
        if (slice_end - slice_start > 1e-4f)
        {
            segments.push_back({slice_start, slice_end, source_start, source_end});
        }
    };
    add(0.0f, target_low, 0.0f, low);
    const Float middle_start = target_low;
    const Float middle_end = target - target_high;
    const Float source_middle = std::max(source - low - high, 0.0001f);
    if (middle_end > middle_start)
    {
        if (tiled)
        {
            Float position = middle_start;
            for (size_t tile = 0; tile < MAX_TILES && position < middle_end - 1e-4f; ++tile)
            {
                const Float tile_end = std::min(position + source_middle, middle_end);
                add(position, tile_end, low, low + (tile_end - position));
                position = tile_end;
            }
        }
        else
        {
            add(middle_start, middle_end, low, low + source_middle);
        }
    }
    add(target - target_high, target, source - high, source);
    return segments;
}

// Clips a segment to the sprite's trimmed pixels (the rest of the source rectangle is transparent)
std::optional<SliceSegment> ClipToTrim(const SliceSegment &segment, const Float trim_start, const Float trim_size)
{
    const Float source_min = std::max(segment.sourceStart, trim_start);
    const Float source_max = std::min(segment.sourceEnd, trim_start + trim_size);
    if (source_max - source_min <= 1e-4f)
    {
        return std::nullopt;
    }
    const Float source_length = segment.sourceEnd - segment.sourceStart;
    const auto to_slice = [&](const Float source_value)
    {
        return segment.sliceStart + (segment.sliceEnd - segment.sliceStart) * (source_value - segment.sourceStart) / source_length;
    };
    return SliceSegment{to_slice(source_min), to_slice(source_max), source_min, source_max};
}

struct AtlasSpriteDraw
{
    std::vector<SpriteQuad> quads;
    std::array<ImVec2, 4> outline;
};

// A component with an 'atlas' text property (the engine's Sprite) draws one sprite of a Sprite
// Slicer atlas, named by its 'sprite' property or chosen by the entity's animation; 'drawMode'
// 1 (sliced) or 2 (tiled) stretches or repeats the middle between the sprite's borders to 'size'
std::optional<AtlasSpriteDraw> CollectAtlasSprite(const EditorState &state, const EditorEntity &entity, const ComponentInstance &component, const ComponentTemplate &component_template, const SpatialTransform &world, const Float center_x, const Float center_y, const ViewTransform &view)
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
    const UInt8 draw_mode_value = ReadFieldValue<UInt8>(component, component_template, "drawMode", FieldKind::UINT8).value_or(0);
    const auto draw_mode = draw_mode_value <= static_cast<UInt8>(resource::SpriteDrawMode::Tiled) ? static_cast<resource::SpriteDrawMode>(draw_mode_value) : resource::SpriteDrawMode::Simple;
    const auto size = ReadFieldValue<std::array<Float, 2>>(component, component_template, "size", FieldKind::FVEC2).value_or(std::array<Float, 2>{0.0f, 0.0f});
    const resource::SpriteQuad quad = resource::GetSlicedSpriteQuad(atlas, atlas.sprites[*sprite_index], draw_mode, FVec2{size[0], size[1]}, pixels_per_unit, flip_x, flip_y);

    const auto to_screen = [&](const Float local_x, const Float local_y)
    {
        const Vector3 rotated = Rotate(world.rotation, Vector3{local_x, local_y, 0.0f});
        return view.ToScreen(center_x + rotated.x, center_y + rotated.y);
    };
    const auto position_at = [&quad](const Float u, const Float v)
    {
        return std::array<Float, 2>{quad.positionRect.x + (quad.positionRect.z - quad.positionRect.x) * u, quad.positionRect.y + (quad.positionRect.w - quad.positionRect.y) * v};
    };
    // (source_x, source_y) are 0..1 across the sprite's trimmed pixels, y up, after flipping
    const auto atlas_uv = [&quad](const Float source_x, const Float source_y)
    {
        const Float stored_x = quad.rotated ? source_y : source_x;
        const Float stored_y = quad.rotated ? source_x : 1.0f - source_y;
        return ImVec2(quad.atlasRect.x + stored_x * quad.atlasRect.z, quad.atlasRect.y + stored_y * quad.atlasRect.w);
    };

    ImU32 tint = IM_COL32_WHITE;
    if (const auto tint_value = ReadFieldValue<std::array<Float, 4>>(component, component_template, "tint", FieldKind::FVEC4))
    {
        tint = ToColor(*tint_value);
    }

    AtlasSpriteDraw draw;
    const Float corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (size_t index = 0; index < 4; ++index)
    {
        const auto position = position_at(corners[index][0], corners[index][1]);
        draw.outline[index] = to_screen(position[0], position[1]);
    }

    if (quad.drawMode == resource::SpriteDrawMode::Simple)
    {
        SpriteQuad sprite;
        sprite.corners = draw.outline;
        for (size_t index = 0; index < 4; ++index)
        {
            const Float u = corners[index][0];
            const Float v = corners[index][1];
            sprite.uvs[index] = atlas_uv(flip_x ? 1.0f - u : u, flip_y ? 1.0f - v : v);
        }
        sprite.texture = preview->image;
        sprite.tint = tint;
        draw.quads.push_back(std::move(sprite));
        return draw;
    }

    // Sliced or tiled: one quad per patch, each mapping linearly onto the atlas
    const Bool tiled = quad.drawMode == resource::SpriteDrawMode::Tiled;
    const auto build_axis = [&](const Float target, const Float source, const Float low, const Float high, const Float trim_start, const Float trim_size)
    {
        std::vector<SliceSegment> clipped;
        for (const auto &segment : BuildSliceSegments(target, source, low, high, tiled))
        {
            if (const auto inside = ClipToTrim(segment, trim_start, trim_size))
            {
                clipped.push_back(*inside);
            }
        }
        return clipped;
    };
    const auto columns = build_axis(quad.sliceTargetSize.x, quad.sliceSourceSize.x, quad.sliceBorder.x, quad.sliceBorder.z, quad.sliceTrimRect.x, quad.sliceTrimRect.z);
    const auto rows = build_axis(quad.sliceTargetSize.y, quad.sliceSourceSize.y, quad.sliceBorder.y, quad.sliceBorder.w, quad.sliceTrimRect.y, quad.sliceTrimRect.w);
    if (quad.sliceTargetSize.x <= 0.0f || quad.sliceTargetSize.y <= 0.0f || quad.sliceTrimRect.z <= 0.0f || quad.sliceTrimRect.w <= 0.0f)
    {
        return draw;
    }
    for (const auto &row : rows)
    {
        for (const auto &column : columns)
        {
            SpriteQuad sprite;
            const Float slice_x[2] = {column.sliceStart, column.sliceEnd};
            const Float slice_y[2] = {row.sliceStart, row.sliceEnd};
            const Float source_x[2] = {column.sourceStart, column.sourceEnd};
            const Float source_y[2] = {row.sourceStart, row.sourceEnd};
            const Int32 patch_corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            for (size_t index = 0; index < 4; ++index)
            {
                const Int32 ix = patch_corners[index][0];
                const Int32 iy = patch_corners[index][1];
                // Slice coordinates run along the flipped sprite, like SliceCoords in sprite.vs
                const Float u = slice_x[ix] / quad.sliceTargetSize.x;
                const Float v = slice_y[iy] / quad.sliceTargetSize.y;
                const auto position = position_at(flip_x ? 1.0f - u : u, flip_y ? 1.0f - v : v);
                sprite.corners[index] = to_screen(position[0], position[1]);
                sprite.uvs[index] = atlas_uv((source_x[ix] - quad.sliceTrimRect.x) / quad.sliceTrimRect.z, (source_y[iy] - quad.sliceTrimRect.y) / quad.sliceTrimRect.w);
            }
            sprite.texture = preview->image;
            sprite.tint = tint;
            draw.quads.push_back(std::move(sprite));
        }
    }
    return draw;
}

// Object layer objects as outlines: map pixels (y down) to the entity's frame (y up); an object's
// rotation turns it clockwise about its (x, y), as in Tiled
void CollectMapObjects(const PreviewTiledMap &map, const SpatialTransform &world, const ViewTransform &view, DrawnEntity &item)
{
    constexpr Int32 ELLIPSE_SEGMENTS = 24;
    constexpr Float POINT_SIZE = 6.0f; // screen pixels
    for (const auto &object : map.objects)
    {
        const Float radians = object.rotation * 3.14159265f / 180.0f;
        const Float cos_r = std::cos(radians);
        const Float sin_r = std::sin(radians);
        const auto to_screen = [&](const Float dx, const Float dy)
        {
            const Float px = object.x + dx * cos_r - dy * sin_r;
            const Float py = object.y + dx * sin_r + dy * cos_r;
            const Vector3 rotated = Rotate(world.rotation, Vector3{px, -py, 0.0f});
            return view.ToScreen(world.position.x + rotated.x, world.position.y + rotated.y);
        };
        MapObjectOverlay overlay;
        overlay.label = object.label;
        switch (object.shape)
        {
        case PreviewMapObjectShape::POINT:
        {
            const ImVec2 center = to_screen(0.0f, 0.0f);
            overlay.outline = {
                ImVec2(center.x, center.y - POINT_SIZE), ImVec2(center.x + POINT_SIZE, center.y),
                ImVec2(center.x, center.y + POINT_SIZE), ImVec2(center.x - POINT_SIZE, center.y),
            };
            break;
        }
        case PreviewMapObjectShape::ELLIPSE:
            for (Int32 index = 0; index < ELLIPSE_SEGMENTS; ++index)
            {
                const Float angle = static_cast<Float>(index) * 2.0f * 3.14159265f / static_cast<Float>(ELLIPSE_SEGMENTS);
                overlay.outline.push_back(to_screen(object.width * 0.5f * (1.0f + std::cos(angle)), object.height * 0.5f * (1.0f + std::sin(angle))));
            }
            break;
        case PreviewMapObjectShape::POLYGON:
        case PreviewMapObjectShape::POLYLINE:
            for (const auto &[px, py] : object.points)
            {
                overlay.outline.push_back(to_screen(px, py));
            }
            overlay.closed = object.shape == PreviewMapObjectShape::POLYGON;
            break;
        case PreviewMapObjectShape::RECTANGLE:
            overlay.outline = {
                to_screen(0.0f, 0.0f), to_screen(object.width, 0.0f),
                to_screen(object.width, object.height), to_screen(0.0f, object.height),
            };
            break;
        }
        if (!overlay.outline.empty())
        {
            item.mapObjects.push_back(std::move(overlay));
        }
    }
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
    CollectMapObjects(*map, world, view, item);
}

std::optional<Vector3> ReadAnchor(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name)
{
    if (const auto anchor2 = ReadFieldValue<std::array<Float, 2>>(component, component_template, name, FieldKind::FVEC2))
    {
        return Vector3{(*anchor2)[0], (*anchor2)[1], 0.0f};
    }
    return ReadFieldValue<Vector3>(component, component_template, name, FieldKind::FVEC3);
}

// A joint (any component with a 'connectedEntity' reference) links its 'anchor' on this entity to
// its 'connectedAnchor' on the connected one; both anchors are in their body's local frame
void CollectJoint(const EditorState &state, const ComponentInstance &component, const ComponentTemplate &component_template, const SpatialTransform &world, const ViewTransform &view, DrawnEntity &item)
{
    const auto *field = FindField(component_template, "connectedEntity");
    if (!field || !IsEntityReferenceType(field->typeName))
    {
        return;
    }
    const auto connected_id = ReadFieldValue<UInt64>(component, component_template, "connectedEntity", FieldKind::UINT64);
    const Vector3 anchor = ReadAnchor(component, component_template, "anchor").value_or(Vector3{});
    const Vector3 rotated_anchor = Rotate(world.rotation, anchor);
    const ImVec2 start = view.ToScreen(world.position.x + rotated_anchor.x, world.position.y + rotated_anchor.y);

    // A small cross marks the anchor
    constexpr Float CROSS = 4.0f;
    item.gizmos.push_back({ImVec2(start.x - CROSS, start.y - CROSS), ImVec2(start.x + CROSS, start.y + CROSS)});
    item.gizmos.push_back({ImVec2(start.x - CROSS, start.y + CROSS), ImVec2(start.x + CROSS, start.y - CROSS)});
    if (!connected_id || !FindEntity(state.scene, *connected_id))
    {
        return;
    }
    const auto connected_world = ComputeWorldTransform(state.scene, state.registry, *connected_id);
    const Vector3 connected_anchor = Rotate(connected_world.rotation, ReadAnchor(component, component_template, "connectedAnchor").value_or(Vector3{}));
    const ImVec2 end = view.ToScreen(connected_world.position.x + connected_anchor.x, connected_world.position.y + connected_anchor.y);
    item.gizmos.push_back({start, end});
    item.gizmos.push_back({ImVec2(end.x - CROSS, end.y - CROSS), ImVec2(end.x + CROSS, end.y + CROSS)});
    item.gizmos.push_back({ImVec2(end.x - CROSS, end.y + CROSS), ImVec2(end.x + CROSS, end.y - CROSS)});
}

// A 2D spot light ('radius' with 'outerAngle', half angles in degrees) shines along the
// entity's local +X axis; the outer cone is the pick shape, the inner cone edges are gizmos
Bool CollectSpotCone(const ComponentInstance &component, const ComponentTemplate &component_template, const SpatialTransform &world, const Float center_x, const Float center_y, const ViewTransform &view, DrawnEntity &item)
{
    const auto radius = ReadFieldValue<Float>(component, component_template, "radius", FieldKind::FLOAT);
    const auto outer_angle = ReadFieldValue<Float>(component, component_template, "outerAngle", FieldKind::FLOAT);
    if (!radius || !outer_angle)
    {
        return false;
    }
    const Float outer = std::clamp(*outer_angle, 0.0f, 180.0f) * PI / 180.0f;
    const Float inner = std::clamp(ReadFieldValue<Float>(component, component_template, "innerAngle", FieldKind::FLOAT).value_or(*outer_angle), 0.0f, *outer_angle) * PI / 180.0f;
    const Vector3 direction = Rotate(world.rotation, Vector3{1.0f, 0.0f, 0.0f});
    const Float heading = std::atan2(direction.y, direction.x);
    const Float length = std::abs(*radius);
    const ImVec2 center = view.ToScreen(center_x, center_y);
    const auto point_at = [&](const Float angle)
    {
        return view.ToScreen(center_x + std::cos(heading + angle) * length, center_y + std::sin(heading + angle) * length);
    };

    ShapeOutline cone;
    if (outer < PI)
    {
        cone.polygon.push_back(center);
    }
    for (Int32 index = 0; index <= ARC_SEGMENTS; ++index)
    {
        cone.polygon.push_back(point_at(-outer + 2.0f * outer * static_cast<Float>(index) / static_cast<Float>(ARC_SEGMENTS)));
    }
    item.shapes.push_back(std::move(cone));
    if (inner > 0.0f && inner < outer)
    {
        item.gizmos.push_back({center, point_at(-inner)});
        item.gizmos.push_back({center, point_at(inner)});
    }
    return true;
}

// World units per unit of 'scale' for text: about a 7-unit capital height, as pixel fonts in games use
constexpr Float TEXT_WORLD_SIZE = 10.0f;

// A 'text' property is drawn at the entity, sized by 'scale', coloured by 'color' or 'tint' and
// placed by 'align' (0 left, 1 centre, 2 right), like a game's label component
void CollectText(const ComponentInstance &component, const ComponentTemplate &component_template, const Float center_x, const Float center_y, const ViewTransform &view, DrawnEntity &item)
{
    const auto text = ReadTextField(component, component_template, "text");
    if (!text || text->empty())
    {
        return;
    }
    const Float scale = ReadFieldValue<Float>(component, component_template, "scale", FieldKind::FLOAT).value_or(1.0f);
    const Float size = std::max(1.0f, TEXT_WORLD_SIZE * (scale > 0.0f ? scale : 1.0f) * view.zoom);
    ImU32 color = IM_COL32_WHITE;
    if (const auto value = ReadFieldValue<std::array<Float, 4>>(component, component_template, "color", FieldKind::FVEC4))
    {
        color = ToColor(*value);
    }
    else if (const auto tint = ReadFieldValue<std::array<Float, 4>>(component, component_template, "tint", FieldKind::FVEC4))
    {
        color = ToColor(*tint);
    }
    const Int32 align = ReadFieldValue<Int32>(component, component_template, "align", FieldKind::INT32).value_or(0);
    const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text->c_str());
    const ImVec2 anchor = view.ToScreen(center_x, center_y);
    const Float left = anchor.x - (align == 1 ? extent.x * 0.5f : (align == 2 ? extent.x : 0.0f));
    const Float top = anchor.y - extent.y * 0.5f;
    item.texts.push_back({ImVec2(left, top), size, color, *text});

    ShapeOutline shape;
    shape.polygon = {ImVec2(left, top + extent.y), ImVec2(left + extent.x, top + extent.y), ImVec2(left + extent.x, top), ImVec2(left, top)};
    shape.isSprite = true;
    item.shapes.push_back(std::move(shape));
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
        CollectJoint(state, component, *component_template, world, view, item);
        if (auto atlas_sprite = CollectAtlasSprite(state, entity, component, *component_template, world, center_x, center_y, view))
        {
            ShapeOutline shape;
            shape.polygon.assign(atlas_sprite->outline.begin(), atlas_sprite->outline.end());
            shape.isSprite = true;
            shapes.push_back(std::move(shape));
            for (auto &sprite : atlas_sprite->quads)
            {
                item.sprites.push_back(std::move(sprite));
            }
            continue;
        }
        CollectText(component, *component_template, center_x, center_y, view, item);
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
        if (CollectSpotCone(component, *component_template, world, center_x, center_y, view, item))
        {
            continue;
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
    if (ImGui::Checkbox("3D", &viewport.is3D))
    {
        viewport.requestFrameAll = true;
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Perspective view of the X/Y/Z world (chosen per scene: on for scenes with a\nPerspectiveCamera, MeshPrimitive, DirectionalLight or 3D physics)");
    }
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &viewport.showGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Labels", &viewport.showLabels);
    ImGui::SameLine();
    ImGui::Checkbox("Shapes", &viewport.showShapes);
    if (!viewport.is3D)
    {
        ImGui::SameLine();
        ImGui::Checkbox("Sprites", &viewport.showSprites);
        ImGui::SameLine();
        ImGui::Checkbox("Map Objects", &viewport.showMapObjects);
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Outline the objects of Tiled maps' object layers (spawns, doors, NPCs...)");
        }
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0f);
    static const std::vector<Float> SNAP_STEPS_2D = {0.0f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f};
    static const std::vector<Float> SNAP_STEPS_3D = {0.0f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f};
    const auto &SNAP_STEPS = viewport.is3D ? SNAP_STEPS_3D : SNAP_STEPS_2D;
    char snap_label[32];
    std::snprintf(snap_label, sizeof(snap_label), viewport.snap > 0.0f ? "%g" : "off", viewport.snap);
    if (ImGui::BeginCombo("Snap", snap_label))
    {
        for (const Float step : SNAP_STEPS)
        {
            char label[32];
            std::snprintf(label, sizeof(label), step > 0.0f ? "%g" : "off", step);
            if (ImGui::Selectable(label, viewport.snap == step))
            {
                viewport.snap = step;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Dragged entities and placed sprites land on multiples of this (hold Ctrl to snap to the grid instead)");
    }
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
    if (ImGui::IsItemHovered() && viewport.is3D)
    {
        ImGui::SetTooltip("Left click: select    Left drag: move over the level plane (drag the X/Y/Z handles to lock an axis)\nRight drag (or Alt+left drag to pan): orbit    Middle drag: pan    Wheel: zoom\nRight button + WASD/QE: fly (Shift: faster)    F: frame selected    Home: frame all\nMeshPrimitive shapes are shaded by the scene's first DirectionalLight; cameras show their\nfrustum, lights their direction, and colliders (BoxCollider, SphereCollider, CapsuleCollider,\nCharacterController) their outline. Prefabs dropped from Assets land on the ground under the cursor.\nEntity > 3D Object / Light / Camera create entities at the point the view orbits; Entity > Fit Collider\nto Shape gives the selected shapes a static body and a collider of the same size.\nLabels name the top-level entities (children are named when selected).");
    }
    else if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Left click: select    Left drag: move (drag the red/green handle to lock an axis)\nMiddle/right drag: pan    Wheel: zoom    F: frame selected    Home: frame all\nShows the X/Y plane of each entity's Transform, plus shapes from\n'halfExtents' and 'radius' properties, and sprites from 'texture' properties\n(path relative to the scene file, sized by 'halfExtents', with optional 'tint', 'layer' and 'flipX').\nSprite components draw a sprite of a Sprite Slicer atlas ('atlas', 'sprite', 'pixelsPerUnit',\n'tint', 'flipX', 'flipY'; 'drawMode' Sliced/Tiled with 'size' uses the sprite's borders);\na SpriteAnimator's 'animation' plays while 'playing' is set.\nJoints ('connectedEntity', 'anchor', 'connectedAnchor') draw a link between the bodies;\n2D spot lights ('radius', 'outerAngle', 'innerAngle') draw their cone along local +X.\n'text' properties draw as text, sized by 'scale', coloured by 'color' or 'tint', placed by 'align'.");
    }
}
struct SceneMap
{
    EntityId entity{NO_ENTITY};
    std::filesystem::path file;
    const PreviewTiledMap *map{nullptr};
    SpatialTransform world;
};

std::vector<SceneMap> CollectSceneMaps(const EditorState &state)
{
    std::vector<SceneMap> maps;
    for (const auto id : CollectPreOrder(state.scene))
    {
        const auto &entity = state.scene.entities.at(id);
        for (const auto &component : entity.components)
        {
            const auto *component_template = component.templateMissing ? nullptr : state.registry.Find(component.templateName);
            if (!component_template)
            {
                continue;
            }
            const auto tilemap = ReadTextField(component, *component_template, "tilemap");
            if (!tilemap || tilemap->empty())
            {
                continue;
            }
            SceneMap scene_map;
            scene_map.entity = id;
            scene_map.file = ResolveTexturePath(state, *tilemap);
            scene_map.map = GetTiledMapCache().Get(scene_map.file, state.time);
            scene_map.world = ComputeWorldTransform(state.scene, state.registry, id);
            maps.push_back(std::move(scene_map));
        }
    }
    return maps;
}

std::string FormatNumber(const Float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.2f", static_cast<Double>(value));
    return text;
}
} // namespace

PlayValues GetPlayValues(const EditorState &state, const std::optional<std::pair<Float, Float>> &scene_point)
{
    PlayValues values;
    if (!state.scenePath.empty())
    {
        values["scene"] = state.scenePath.string();
        values["sceneAsset"] = state.project ? ToAssetPath(*state.project, state.scenePath).value_or(state.scenePath.string()) : state.scenePath.string();
    }
    const auto maps = CollectSceneMaps(state);
    const SceneMap *chosen = nullptr;
    if (scene_point)
    {
        values["x"] = FormatNumber(scene_point->first);
        values["y"] = FormatNumber(scene_point->second);
        // The last map drawn under the point, as it is the one on top
        for (const auto &scene_map : maps)
        {
            if (!scene_map.map)
            {
                continue;
            }
            const Vector3 local = Rotate(Conjugate(scene_map.world.rotation), Vector3{scene_point->first - scene_map.world.position.x, scene_point->second - scene_map.world.position.y, 0.0f});
            const Float map_x = local.x;
            const Float map_y = -local.y;
            const auto width = static_cast<Float>(scene_map.map->width * scene_map.map->tileWidth);
            const auto height = static_cast<Float>(scene_map.map->height * scene_map.map->tileHeight);
            if (map_x < 0.0f || map_y < 0.0f || map_x >= width || map_y >= height)
            {
                continue;
            }
            chosen = &scene_map;
            values["mapX"] = FormatNumber(map_x);
            values["mapY"] = FormatNumber(map_y);
            values["tileX"] = FormatNumber(map_x / static_cast<Float>(scene_map.map->tileWidth));
            values["tileY"] = FormatNumber(map_y / static_cast<Float>(scene_map.map->tileHeight));
        }
    }
    if (!chosen)
    {
        for (const auto &scene_map : maps)
        {
            if (scene_map.entity == state.selection)
            {
                chosen = &scene_map;
                break;
            }
        }
    }
    if (!chosen && !maps.empty())
    {
        chosen = &maps.front();
    }
    if (chosen)
    {
        values["map"] = chosen->file.stem().string();
        values["mapFile"] = chosen->file.string();
    }
    return values;
}

namespace
{
// Right click (without dragging) in the Scene view
void DrawContextMenu(const EditorState &state, UiState &ui)
{
    if (!ImGui::BeginPopup("SceneContextMenu"))
    {
        return;
    }
    const std::pair<Float, Float> point{ui.viewport.contextX, ui.viewport.contextY};
    PlayValues values = GetPlayValues(state, point);
    if (ui.viewport.is3D)
    {
        values["z"] = FormatNumber(ui.viewport.contextZ);
    }
    const auto map = values.find("map");
    if (ui.viewport.is3D)
    {
        ImGui::TextDisabled("%s, %s, %s", values.at("x").c_str(), values.at("y").c_str(), values.at("z").c_str());
    }
    else if (values.count("tileX"))
    {
        ImGui::TextDisabled("%s, tile %s, %s", map->second.c_str(), values.at("tileX").c_str(), values.at("tileY").c_str());
    }
    else
    {
        ImGui::TextDisabled("%s, %s", values.at("x").c_str(), values.at("y").c_str());
    }
    ImGui::Separator();
    const Bool can_play = GameProcess::IsSupported() && ui.gameConfigured && !ui.gameRunning;
    if (ImGui::MenuItem("Play From Here", nullptr, false, can_play))
    {
        ui.playRequest = values;
    }
    if (!GameProcess::IsSupported())
    {
        ImGui::TextDisabled("Starting a game needs the desktop editor");
    }
    else if (!ui.gameConfigured)
    {
        ImGui::TextDisabled("Choose the game in File > Settings first");
    }
    else if (ui.gameRunning)
    {
        ImGui::TextDisabled("The game is running");
    }
    ImGui::EndPopup();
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

    if (viewport.modeScene != state.scenePath)
    {
        viewport.modeScene = state.scenePath;
        viewport.is3D = SceneLooks3D(state);
        viewport.requestFrameAll = true;
    }
    if (viewport.is3D)
    {
        DrawViewport3D(state, ui, canvas_origin, canvas_size, hovered, active);
        DrawContextMenu(state, ui);
        ImGui::End();
        return;
    }

    std::vector<DrawnEntity> drawn;
    ViewTransform view{canvas_origin, canvas_size, viewport.centerX, viewport.centerY, viewport.zoom};
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(ASSET_PAYLOAD))
        {
            AssetDrag drag;
            std::memcpy(&drag, payload->Data, std::min(sizeof(drag), static_cast<size_t>(payload->DataSize)));
            const ImVec2 point = view.ToWorld(io.MousePos);
            const Float step = viewport.snap > 0.0f ? viewport.snap : 1.0f;
            const Float x = std::round(point.x / step) * step;
            const Float y = std::round(point.y / step) * step;
            const std::string reference = drag.reference;
            if (drag.sprite[0] != 0 || drag.animation[0] != 0)
            {
                CreateSpriteEntity(state, drag, x, y);
            }
            else if (reference.size() > std::strlen(PREFAB_EXTENSION) &&
                     reference.compare(reference.size() - std::strlen(PREFAB_EXTENSION), std::strlen(PREFAB_EXTENSION), PREFAB_EXTENSION) == 0)
            {
                PlacePrefab(state, reference, x, y);
            }
        }
        ImGui::EndDragDropTarget();
    }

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
    constexpr Float CLICK_SLOP_SQUARED = 16.0f;
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < CLICK_SLOP_SQUARED)
    {
        const ImVec2 point = view.ToWorld(io.MousePos);
        viewport.contextX = point.x;
        viewport.contextY = point.y;
        ImGui::OpenPopup("SceneContextMenu");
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
        // Ctrl+click adds to or removes from the selection; clicking a selected entity keeps the
        // group so it can be dragged together
        if (io.KeyCtrl && axis < 0)
        {
            ToggleSelected(state, picked);
            picked = IsSelected(state, picked) ? picked : NO_ENTITY;
        }
        else if (!IsSelected(state, picked))
        {
            Select(state, picked);
        }
        else if (picked != state.selection)
        {
            // Out of the group and back in as its primary entity, shown in the Inspector
            ToggleSelected(state, picked);
            ToggleSelected(state, picked);
        }
        viewport.isDraggingEntity = picked != NO_ENTITY;
        viewport.dragAxis = axis;
        viewport.dragGroup.clear();
        if (viewport.isDraggingEntity)
        {
            const auto world = ComputeWorldTransform(state.scene, state.registry, picked);
            viewport.dragStartWorldX = world.position.x;
            viewport.dragStartWorldY = world.position.y;
            viewport.dragStartMouseX = io.MousePos.x;
            viewport.dragStartMouseY = io.MousePos.y;
            for (const auto id : GetSelectedRoots(state))
            {
                if (id != picked && !IsAncestor(state.scene, id, picked) && !IsAncestor(state.scene, picked, id))
                {
                    const auto other = ComputeWorldTransform(state.scene, state.registry, id);
                    viewport.dragGroup.push_back({id, {other.position.x, other.position.y}});
                }
            }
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
            else if (viewport.snap > 0.0f)
            {
                target_x = std::round(target_x / viewport.snap) * viewport.snap;
                target_y = std::round(target_y / viewport.snap) * viewport.snap;
            }
            if (viewport.dragAxis == 0)
            {
                target_y = viewport.dragStartWorldY;
            }
            else if (viewport.dragAxis == 1)
            {
                target_x = viewport.dragStartWorldX;
            }
            BeginContinuousEdit(state, viewport.dragGroup.empty() ? "Move " + entity->name : "Move " + std::to_string(viewport.dragGroup.size() + 1) + " entities");
            const auto move_to = [&state](EditorEntity &moved, const Float x, const Float y)
            {
                const auto current_world = ComputeWorldTransform(state.scene, state.registry, moved.id);
                if (WriteWorldPosition(state.scene, state.registry, moved.id, Vector3{x, y, current_world.position.z}))
                {
                    MarkDirty(state);
                }
            };
            move_to(*entity, target_x, target_y);
            for (const auto &[id, start] : viewport.dragGroup)
            {
                if (auto *other = FindEntity(state.scene, id))
                {
                    move_to(*other, start[0] + target_x - viewport.dragStartWorldX, start[1] + target_y - viewport.dragStartWorldY);
                }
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
        for (const auto &item : drawn)
        {
            for (const auto &text : item.texts)
            {
                draw_list->AddText(ImGui::GetFont(), text.size, text.position, text.color, text.text.c_str());
            }
        }
    }

    if (state.project && state.project->viewWidth > 0.0f && state.project->viewHeight > 0.0f)
    {
        for (const auto &item : drawn)
        {
            const auto *entity = FindEntity(state.scene, item.id);
            const Bool is_camera = entity && std::any_of(
                                                 entity->components.begin(), entity->components.end(),
                                                 [](const auto &component)
                                                 {
                                                     const std::string &name = component.templateName;
                                                     return name.size() >= 6 && name.compare(name.size() - 6, 6, "Camera") == 0;
                                                 }
                                             );
            if (!is_camera)
            {
                continue;
            }
            const Float half_width = state.project->viewWidth * 0.5f;
            const Float half_height = state.project->viewHeight * 0.5f;
            const ImVec2 top_left = view.ToScreen(item.world.position.x - half_width, item.world.position.y + half_height);
            const ImVec2 bottom_right = view.ToScreen(item.world.position.x + half_width, item.world.position.y - half_height);
            draw_list->AddRect(top_left, bottom_right, IM_COL32(255, 220, 120, 150), 0.0f, 0, 1.5f);
            draw_list->AddText(ImVec2(top_left.x + 4.0f, top_left.y + 2.0f), IM_COL32(255, 220, 120, 170), "camera view");
        }
    }
    for (const auto &item : drawn)
    {
        const Bool is_selected = IsSelected(state, item.id);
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
        if (viewport.showMapObjects)
        {
            for (const auto &object : item.mapObjects)
            {
                draw_list->AddPolyline(object.outline.data(), static_cast<Int32>(object.outline.size()), MAP_OBJECT_COLOR, object.closed ? ImDrawFlags_Closed : ImDrawFlags_None, 1.5f);
                if (viewport.showLabels && !object.label.empty())
                {
                    ImVec2 top_left = object.outline.front();
                    for (const auto &point : object.outline)
                    {
                        top_left.x = std::min(top_left.x, point.x);
                        top_left.y = std::min(top_left.y, point.y);
                    }
                    draw_list->AddText(ImVec2(top_left.x + 2.0f, top_left.y - ImGui::GetTextLineHeight()), MAP_OBJECT_LABEL_COLOR, object.label.c_str());
                }
            }
        }
        if (viewport.showShapes)
        {
            for (const auto &gizmo : item.gizmos)
            {
                draw_list->AddPolyline(gizmo.data(), static_cast<Int32>(gizmo.size()), is_selected ? SELECTED_COLOR : GIZMO_COLOR, ImDrawFlags_None, 1.5f);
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
    DrawContextMenu(state, ui);
    ImGui::End();
}
} // namespace editor
