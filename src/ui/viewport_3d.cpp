#include "viewport_3d.h"
#include "asset_utils.h"
#include "ui_state.h"
#include "graphics/primitive_geometry.h"
#include "scene/editor_scene_utils.h"
#include "scene/prefab_utils.h"
#include "scene/transform_utils.h"
#include "state/editor_state.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Float PI = 3.14159265358979f;
constexpr Float NEAR_PLANE = 0.05f;
constexpr Float FIELD_OF_VIEW = 60.0f * PI / 180.0f;
constexpr Float MARKER_RADIUS = 4.5f;
constexpr Float PICK_RADIUS = 9.0f;
constexpr Float AXIS_PICK_DISTANCE = 6.0f;
constexpr Float GIZMO_SCREEN_FRACTION = 0.09f;
constexpr Float MIN_DISTANCE = 0.5f;
constexpr Float MAX_DISTANCE = 5000.0f;
constexpr Float MAX_PITCH = 1.55f;
constexpr Int32 CIRCLE_SEGMENTS = 32;

const ImU32 BACKGROUND_COLOR = IM_COL32(36, 38, 43, 255);
const ImU32 GRID_MINOR_COLOR = IM_COL32(255, 255, 255, 18);
const ImU32 GRID_MAJOR_COLOR = IM_COL32(255, 255, 255, 40);
const ImU32 ENTITY_COLOR = IM_COL32(200, 205, 215, 255);
const ImU32 SELECTED_COLOR = IM_COL32(255, 170, 40, 255);
const ImU32 SHAPE_COLOR = IM_COL32(90, 220, 140, 190);
const ImU32 LIGHT_COLOR = IM_COL32(255, 230, 120, 200);
const ImU32 CAMERA_COLOR = IM_COL32(255, 220, 120, 170);
const ImU32 LABEL_COLOR = IM_COL32(220, 220, 220, 200);
const std::array<ImU32, 3> AXIS_COLORS = {IM_COL32(230, 80, 80, 255), IM_COL32(110, 210, 90, 255), IM_COL32(80, 140, 240, 255)};
const std::array<ImU32, 3> GROUND_AXIS_COLORS = {IM_COL32(230, 80, 80, 150), IM_COL32(110, 210, 90, 150), IM_COL32(80, 140, 240, 150)};

Vector3 Add(const Vector3 &a, const Vector3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vector3 Subtract(const Vector3 &a, const Vector3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vector3 Scale(const Vector3 &v, const Float s) { return {v.x * s, v.y * s, v.z * s}; }
Vector3 Multiply(const Vector3 &a, const Vector3 &b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
Float Dot(const Vector3 &a, const Vector3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector3 Cross(const Vector3 &a, const Vector3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Float Length(const Vector3 &v) { return std::sqrt(Dot(v, v)); }
Vector3 Normalized(const Vector3 &v)
{
    const Float length = Length(v);
    return length > 0.0f ? Scale(v, 1.0f / length) : Vector3{0.0f, 1.0f, 0.0f};
}
Vector3 ToVector(const std::array<Float, 3> &values) { return {values[0], values[1], values[2]}; }
std::array<Float, 3> ToArray(const Vector3 &v) { return {v.x, v.y, v.z}; }
Float Component(const Vector3 &v, const Int32 axis) { return axis == 0 ? v.x : (axis == 1 ? v.y : v.z); }
Vector3 AxisVector(const Int32 axis) { return {axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f}; }

// The engine's convention (math::quatLookAt): +X right, +Y up, +Z forward
Quaternion LookRotation(const Vector3 &direction)
{
    const Vector3 forward = Normalized(direction);
    const Float yaw = std::atan2(forward.x, forward.z);
    const Float pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
    const Float sy = std::sin(yaw * 0.5f), cy = std::cos(yaw * 0.5f);
    const Float sp = std::sin(-pitch * 0.5f), cp = std::cos(-pitch * 0.5f);
    return Normalize(Quaternion{cy * sp, sy * cp, -sy * sp, cy * cp});
}

struct Camera3D
{
    Vector3 eye;
    Vector3 forward;
    Vector3 right;
    Vector3 up;
    ImVec2 origin;
    ImVec2 size;
    Float focal{1.0f};

    Vector3 ToView(const Vector3 &point) const
    {
        const Vector3 offset = Subtract(point, eye);
        return {Dot(offset, right), Dot(offset, up), Dot(offset, forward)};
    }

    ImVec2 ViewToScreen(const Vector3 &view) const
    {
        return {origin.x + size.x * 0.5f + view.x / view.z * focal, origin.y + size.y * 0.5f - view.y / view.z * focal};
    }

    std::optional<ImVec2> Project(const Vector3 &point) const
    {
        const Vector3 view = ToView(point);
        if (view.z < NEAR_PLANE)
        {
            return std::nullopt;
        }
        return ViewToScreen(view);
    }

    Vector3 Ray(const ImVec2 &screen) const
    {
        const Float x = (screen.x - origin.x - size.x * 0.5f) / focal;
        const Float y = -(screen.y - origin.y - size.y * 0.5f) / focal;
        return Normalized(Add(forward, Add(Scale(right, x), Scale(up, y))));
    }

    // World units per pixel at a point's depth
    Float UnitsPerPixel(const Vector3 &point) const
    {
        return std::max(ToView(point).z, NEAR_PLANE) / focal;
    }
};

Camera3D MakeCamera(const ViewportState &viewport, const ImVec2 &origin, const ImVec2 &size)
{
    Camera3D camera;
    camera.forward = Normalized({std::sin(viewport.orbitYaw) * std::cos(viewport.orbitPitch), -std::sin(viewport.orbitPitch), std::cos(viewport.orbitYaw) * std::cos(viewport.orbitPitch)});
    camera.right = Normalized({camera.forward.z, 0.0f, -camera.forward.x});
    camera.up = Cross(camera.forward, camera.right);
    camera.eye = Subtract(ToVector(viewport.orbitTarget), Scale(camera.forward, viewport.orbitDistance));
    camera.origin = origin;
    camera.size = size;
    camera.focal = size.y * 0.5f / std::tan(FIELD_OF_VIEW * 0.5f);
    return camera;
}

std::optional<Vector3> IntersectLevelPlane(const Camera3D &camera, const ImVec2 &screen, const Float height)
{
    const Vector3 ray = camera.Ray(screen);
    if (std::abs(ray.y) < 1e-5f)
    {
        return std::nullopt;
    }
    const Float distance = (height - camera.eye.y) / ray.y;
    if (distance <= 0.0f)
    {
        return std::nullopt;
    }
    return Add(camera.eye, Scale(ray, distance));
}

const ComponentTemplate *FindValidTemplate(const EditorState &state, const ComponentInstance &component)
{
    const auto *component_template = state.registry.Find(component.templateName);
    if (!component_template || component.templateMissing || component.data.size() != component_template->size)
    {
        return nullptr;
    }
    return component_template;
}

template <typename T> std::optional<T> ReadScalar(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const FieldKind kind)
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

template <size_t N> std::optional<std::array<Float, N>> ReadFloats(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name)
{
    const auto *field = FindField(component_template, name);
    if (!field || field->type.scalarKind != FieldKind::FLOAT || field->type.scalarCount != N || field->arrayCount != 1 ||
        field->offset + sizeof(Float) * N > component.data.size())
    {
        return std::nullopt;
    }
    std::array<Float, N> values{};
    std::memcpy(values.data(), component.data.data() + field->offset, sizeof(Float) * N);
    return values;
}

template <typename T> void WriteScalar(ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const T value)
{
    const auto *field = FindField(component_template, name);
    if (field && field->type.size == sizeof(T) && field->offset + sizeof(T) <= component.data.size())
    {
        std::memcpy(component.data.data() + field->offset, &value, sizeof(T));
    }
}

template <size_t N> void WriteFloats(ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const std::array<Float, N> &values)
{
    const auto *field = FindField(component_template, name);
    if (field && field->type.scalarKind == FieldKind::FLOAT && field->type.scalarCount == N && field->offset + sizeof(Float) * N <= component.data.size())
    {
        std::memcpy(component.data.data() + field->offset, values.data(), sizeof(Float) * N);
    }
}

struct PrimitiveInfo
{
    Int32 shape{0};
    Vector3 size{1.0f, 1.0f, 1.0f};
    std::array<Float, 4> color{1.0f, 1.0f, 1.0f, 1.0f};
    Vector3 emissive;
};

std::optional<PrimitiveInfo> ReadPrimitive(const EditorState &state, const EditorEntity &entity)
{
    const auto *component = FindComponent(entity, "MeshPrimitive");
    const auto *component_template = component ? FindValidTemplate(state, *component) : nullptr;
    if (!component_template)
    {
        return std::nullopt;
    }
    PrimitiveInfo info;
    info.shape = ReadScalar<Int32>(*component, *component_template, "shape", FieldKind::INT32).value_or(0);
    if (const auto size = ReadFloats<3>(*component, *component_template, "size"))
    {
        info.size = ToVector(*size);
    }
    info.color = ReadFloats<4>(*component, *component_template, "color").value_or(info.color);
    if (const auto emissive = ReadFloats<3>(*component, *component_template, "emissive"))
    {
        info.emissive = ToVector(*emissive);
    }
    return info;
}

const graphics::PrimitiveGeometry &GetGeometry(const Int32 shape, const Vector3 &size)
{
    static std::map<std::tuple<Int32, Float, Float, Float>, graphics::PrimitiveGeometry> cache;
    const auto key = std::make_tuple(shape, size.x, size.y, size.z);
    auto found = cache.find(key);
    if (found == cache.end())
    {
        if (cache.size() > 256)
        {
            cache.clear();
        }
        graphics::PrimitiveGeometry geometry;
        graphics::BuildPrimitiveGeometry(graphics::ToPrimitiveShape(shape), FVec3{size.x, size.y, size.z}, geometry);
        found = cache.emplace(key, std::move(geometry)).first;
    }
    return found->second;
}

Vector3 TransformPoint(const SpatialTransform &world, const Vector3 &local)
{
    return Add(world.position, Rotate(world.rotation, Multiply(local, world.scale)));
}

struct Face
{
    std::array<ImVec2, 4> points;
    Int32 count{0};
    Float depth{0.0f};
    ImU32 color{0};
    EntityId entity{NO_ENTITY};
};

struct Line3D
{
    Vector3 from;
    Vector3 to;
    ImU32 color;
    Float thickness;
};

// Keeps the part of a view-space polygon in front of the near plane
Int32 ClipToNearPlane(const std::array<Vector3, 3> &input, std::array<Vector3, 4> &output)
{
    Int32 count = 0;
    for (size_t index = 0; index < input.size(); ++index)
    {
        const Vector3 &current = input[index];
        const Vector3 &next = input[(index + 1) % input.size()];
        const Bool current_inside = current.z >= NEAR_PLANE;
        const Bool next_inside = next.z >= NEAR_PLANE;
        if (current_inside && count < 4)
        {
            output[count++] = current;
        }
        if (current_inside != next_inside && count < 4)
        {
            const Float t = (NEAR_PLANE - current.z) / (next.z - current.z);
            output[count++] = Add(current, Scale(Subtract(next, current), t));
        }
    }
    return count;
}

ImU32 ShadeColor(const std::array<Float, 4> &color, const Vector3 &emissive, const Float light)
{
    const auto channel = [&](const Float base, const Float glow) { return static_cast<Int32>(std::clamp(base * light + glow, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return IM_COL32(channel(color[0], emissive.x), channel(color[1], emissive.y), channel(color[2], emissive.z), static_cast<Int32>(std::clamp(color[3], 0.05f, 1.0f) * 255.0f));
}

// Faces are depth sorted (painter's algorithm), so long triangles such as a ground plane are
// split until their pieces are small enough to sort against the objects standing on them
void AddFace(const Camera3D &camera, const EntityId id, const Vector3 &a, const Vector3 &b, const Vector3 &c, const ImU32 color, const Int32 depth, std::vector<Face> &faces)
{
    constexpr Float MAX_EDGE = 2.0f;
    constexpr Int32 MAX_SPLITS = 5;
    const Float longest = std::max({Length(Subtract(b, a)), Length(Subtract(c, b)), Length(Subtract(a, c))});
    if (longest > MAX_EDGE && depth < MAX_SPLITS)
    {
        const Vector3 ab = Scale(Add(a, b), 0.5f), bc = Scale(Add(b, c), 0.5f), ca = Scale(Add(c, a), 0.5f);
        AddFace(camera, id, a, ab, ca, color, depth + 1, faces);
        AddFace(camera, id, ab, b, bc, color, depth + 1, faces);
        AddFace(camera, id, ca, bc, c, color, depth + 1, faces);
        AddFace(camera, id, ab, bc, ca, color, depth + 1, faces);
        return;
    }
    const std::array<Vector3, 3> view{camera.ToView(a), camera.ToView(b), camera.ToView(c)};
    std::array<Vector3, 4> clipped;
    const Int32 count = ClipToNearPlane(view, clipped);
    if (count < 3)
    {
        return;
    }
    Face face;
    face.entity = id;
    face.count = count;
    face.color = color;
    for (Int32 corner = 0; corner < count; ++corner)
    {
        face.points[corner] = camera.ViewToScreen(clipped[corner]);
        face.depth += clipped[corner].z;
    }
    face.depth /= static_cast<Float>(count);
    faces.push_back(face);
}

void CollectPrimitiveFaces(const Camera3D &camera, const EntityId id, const SpatialTransform &world, const PrimitiveInfo &primitive, const Vector3 &light_direction, std::vector<Face> &faces)
{
    const auto &geometry = GetGeometry(primitive.shape, primitive.size);
    std::vector<Vector3> positions(geometry.vertices.size());
    for (size_t index = 0; index < geometry.vertices.size(); ++index)
    {
        const auto &position = geometry.vertices[index].position;
        positions[index] = TransformPoint(world, Vector3{position.x, position.y, position.z});
    }
    for (size_t index = 0; index + 2 < geometry.indices.size(); index += 3)
    {
        const Vector3 &a = positions[geometry.indices[index]];
        const Vector3 &b = positions[geometry.indices[index + 1]];
        const Vector3 &c = positions[geometry.indices[index + 2]];
        // The engine winds its triangles clockwise seen from outside
        const Vector3 outward = Cross(Subtract(c, a), Subtract(b, a));
        if (Length(outward) < 1e-9f || Dot(outward, Subtract(camera.eye, a)) <= 0.0f)
        {
            continue;
        }
        const Float lambert = std::max(0.0f, -Dot(Normalized(outward), light_direction));
        AddFace(camera, id, a, b, c, ShadeColor(primitive.color, primitive.emissive, 0.38f + 0.62f * lambert), 0, faces);
    }
}

void AddBoxLines(const SpatialTransform &world, const Vector3 &center, const Vector3 &half, const ImU32 color, const Float thickness, std::vector<Line3D> &lines)
{
    std::array<Vector3, 8> corners;
    for (Int32 index = 0; index < 8; ++index)
    {
        const Vector3 local{center.x + ((index & 1) ? half.x : -half.x), center.y + ((index & 2) ? half.y : -half.y), center.z + ((index & 4) ? half.z : -half.z)};
        corners[index] = TransformPoint(world, local);
    }
    static const std::array<std::pair<Int32, Int32>, 12> EDGES = {{{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}};
    for (const auto &[from, to] : EDGES)
    {
        lines.push_back({corners[from], corners[to], color, thickness});
    }
}

void AddCircleLines(const SpatialTransform &world, const Vector3 &center, const Float radius, const Int32 normal_axis, const ImU32 color, std::vector<Line3D> &lines)
{
    Vector3 previous;
    for (Int32 segment = 0; segment <= CIRCLE_SEGMENTS; ++segment)
    {
        const Float angle = 2.0f * PI * static_cast<Float>(segment) / static_cast<Float>(CIRCLE_SEGMENTS);
        const Float u = std::cos(angle) * radius, v = std::sin(angle) * radius;
        const Vector3 offset = normal_axis == 0 ? Vector3{0.0f, u, v} : (normal_axis == 1 ? Vector3{u, 0.0f, v} : Vector3{u, v, 0.0f});
        const Vector3 point = TransformPoint(world, Add(center, offset));
        if (segment > 0)
        {
            lines.push_back({previous, point, color, 1.5f});
        }
        previous = point;
    }
}

// Light directions, camera frustums and physics shapes of one entity
void CollectGizmos(const EditorState &state, const EditorEntity &entity, const SpatialTransform &world, const Bool selected, const Bool show_shapes, std::vector<Line3D> &lines)
{
    SpatialTransform unscaled = world;
    unscaled.scale = {1.0f, 1.0f, 1.0f};
    for (const auto &component : entity.components)
    {
        const auto *component_template = FindValidTemplate(state, component);
        if (!component_template)
        {
            continue;
        }
        const std::string &name = component.templateName;
        const ImU32 shape_color = selected ? SELECTED_COLOR : SHAPE_COLOR;
        if (name == "DirectionalLight" || name == "SpotLight")
        {
            const Vector3 forward = Rotate(world.rotation, Vector3{0.0f, 0.0f, 1.0f});
            lines.push_back({world.position, Add(world.position, Scale(forward, 2.0f)), selected ? SELECTED_COLOR : LIGHT_COLOR, 2.0f});
            AddCircleLines(unscaled, {}, 0.35f, 2, selected ? SELECTED_COLOR : LIGHT_COLOR, lines);
        }
        else if (name == "PointLight")
        {
            const Float range = ReadScalar<Float>(component, *component_template, "range", FieldKind::FLOAT).value_or(0.0f);
            AddCircleLines(unscaled, {}, 0.3f, 1, selected ? SELECTED_COLOR : LIGHT_COLOR, lines);
            if (selected && range > 0.0f)
            {
                AddCircleLines(unscaled, {}, range, 1, LIGHT_COLOR, lines);
            }
        }
        else if (name == "PerspectiveCamera")
        {
            const Float fov = ReadScalar<Float>(component, *component_template, "yFOVDegrees", FieldKind::FLOAT).value_or(60.0f);
            Float aspect = ReadScalar<Float>(component, *component_template, "aspectRatio", FieldKind::FLOAT).value_or(0.0f);
            aspect = aspect > 0.0f ? aspect : 16.0f / 9.0f;
            constexpr Float LENGTH = 2.0f;
            const Float half_height = LENGTH * std::tan(fov * PI / 360.0f);
            const Float half_width = half_height * aspect;
            std::array<Vector3, 4> corners;
            for (Int32 index = 0; index < 4; ++index)
            {
                corners[index] = TransformPoint(unscaled, Vector3{(index == 0 || index == 3) ? -half_width : half_width, index < 2 ? half_height : -half_height, LENGTH});
            }
            const ImU32 color = selected ? SELECTED_COLOR : CAMERA_COLOR;
            for (Int32 index = 0; index < 4; ++index)
            {
                lines.push_back({world.position, corners[index], color, 1.5f});
                lines.push_back({corners[index], corners[(index + 1) % 4], color, 1.5f});
            }
        }
        else if (!show_shapes)
        {
            continue;
        }
        else if (name == "BoxCollider")
        {
            const auto half = ReadFloats<3>(component, *component_template, "halfExtents").value_or(std::array<Float, 3>{0.5f, 0.5f, 0.5f});
            AddBoxLines(world, {}, ToVector(half), shape_color, 1.5f, lines);
        }
        else if (name == "SphereCollider")
        {
            const Float radius = ReadScalar<Float>(component, *component_template, "radius", FieldKind::FLOAT).value_or(0.5f);
            const Vector3 offset = ToVector(ReadFloats<3>(component, *component_template, "offset").value_or(std::array<Float, 3>{}));
            for (Int32 axis = 0; axis < 3; ++axis)
            {
                AddCircleLines(world, offset, radius, axis, shape_color, lines);
            }
        }
        else if (name == "CharacterController" || name == "CapsuleCollider")
        {
            const Float radius = ReadScalar<Float>(component, *component_template, "radius", FieldKind::FLOAT).value_or(0.3f);
            const Float height = ReadScalar<Float>(component, *component_template, "height", FieldKind::FLOAT).value_or(1.8f);
            // A character's position is its feet; a capsule collider is centred
            const Float bottom = name == "CharacterController" ? radius : -height * 0.5f + radius;
            const Float top = name == "CharacterController" ? height - radius : height * 0.5f - radius;
            AddCircleLines(unscaled, {0.0f, bottom, 0.0f}, radius, 1, shape_color, lines);
            AddCircleLines(unscaled, {0.0f, top, 0.0f}, radius, 1, shape_color, lines);
            AddCircleLines(unscaled, {0.0f, (bottom + top) * 0.5f, 0.0f}, radius, 2, shape_color, lines);
            for (Int32 side = 0; side < 4; ++side)
            {
                const Float angle = PI * 0.5f * static_cast<Float>(side);
                const Vector3 offset{std::cos(angle) * radius, 0.0f, std::sin(angle) * radius};
                lines.push_back({TransformPoint(unscaled, Add(offset, {0.0f, bottom, 0.0f})), TransformPoint(unscaled, Add(offset, {0.0f, top, 0.0f})), shape_color, 1.5f});
            }
        }
    }
}

// Clips a world-space segment to the near plane and draws it
void DrawLine3D(ImDrawList *draw_list, const Camera3D &camera, const Line3D &line)
{
    Vector3 a = camera.ToView(line.from);
    Vector3 b = camera.ToView(line.to);
    if (a.z < NEAR_PLANE && b.z < NEAR_PLANE)
    {
        return;
    }
    if (a.z < NEAR_PLANE)
    {
        a = Add(a, Scale(Subtract(b, a), (NEAR_PLANE - a.z) / (b.z - a.z)));
    }
    else if (b.z < NEAR_PLANE)
    {
        b = Add(b, Scale(Subtract(a, b), (NEAR_PLANE - b.z) / (a.z - b.z)));
    }
    draw_list->AddLine(camera.ViewToScreen(a), camera.ViewToScreen(b), line.color, line.thickness);
}

void DrawGrid3D(ImDrawList *draw_list, const Camera3D &camera, const ViewportState &viewport)
{
    Float step = 1.0f;
    while (viewport.orbitDistance / step > 60.0f)
    {
        step *= 10.0f;
    }
    constexpr Int32 HALF_LINES = 60;
    const Float center_x = std::round(viewport.orbitTarget[0] / step) * step;
    const Float center_z = std::round(viewport.orbitTarget[2] / step) * step;
    const Float extent = step * HALF_LINES;
    for (Int32 index = -HALF_LINES; index <= HALF_LINES; ++index)
    {
        const Float x = center_x + static_cast<Float>(index) * step;
        const Float z = center_z + static_cast<Float>(index) * step;
        const Bool x_major = std::fmod(std::abs(std::round(x / step)), 10.0f) == 0.0f;
        const Bool z_major = std::fmod(std::abs(std::round(z / step)), 10.0f) == 0.0f;
        const ImU32 x_color = std::abs(x) < step * 0.5f ? GROUND_AXIS_COLORS[2] : (x_major ? GRID_MAJOR_COLOR : GRID_MINOR_COLOR);
        const ImU32 z_color = std::abs(z) < step * 0.5f ? GROUND_AXIS_COLORS[0] : (z_major ? GRID_MAJOR_COLOR : GRID_MINOR_COLOR);
        DrawLine3D(draw_list, camera, {{x, 0.0f, center_z - extent}, {x, 0.0f, center_z + extent}, x_color, 1.0f});
        DrawLine3D(draw_list, camera, {{center_x - extent, 0.0f, z}, {center_x + extent, 0.0f, z}, z_color, 1.0f});
    }
}

Bool PointInTriangle(const ImVec2 &p, const ImVec2 &a, const ImVec2 &b, const ImVec2 &c)
{
    const auto sign = [](const ImVec2 &p1, const ImVec2 &p2, const ImVec2 &p3) { return (p1.x - p3.x) * (p2.y - p3.y) - (p2.x - p3.x) * (p1.y - p3.y); };
    const Float d1 = sign(p, a, b), d2 = sign(p, b, c), d3 = sign(p, c, a);
    const Bool has_negative = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
    const Bool has_positive = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
    return !(has_negative && has_positive);
}

Bool FaceContains(const Face &face, const ImVec2 &point)
{
    for (Int32 corner = 1; corner + 1 < face.count; ++corner)
    {
        if (PointInTriangle(point, face.points[0], face.points[corner], face.points[corner + 1]))
        {
            return true;
        }
    }
    return false;
}

Float DistanceToSegment(const ImVec2 &point, const ImVec2 &a, const ImVec2 &b)
{
    const ImVec2 ab{b.x - a.x, b.y - a.y};
    const Float length_squared = ab.x * ab.x + ab.y * ab.y;
    const Float t = length_squared > 0.0f ? std::clamp(((point.x - a.x) * ab.x + (point.y - a.y) * ab.y) / length_squared, 0.0f, 1.0f) : 0.0f;
    const Float dx = point.x - (a.x + ab.x * t), dy = point.y - (a.y + ab.y * t);
    return std::sqrt(dx * dx + dy * dy);
}

Vector3 FindLightDirection(const EditorState &state)
{
    for (const auto &[id, entity] : state.scene.entities)
    {
        if (FindComponent(entity, "DirectionalLight"))
        {
            return Normalized(Rotate(ComputeWorldTransform(state.scene, state.registry, id).rotation, Vector3{0.0f, 0.0f, 1.0f}));
        }
    }
    return Normalized({-0.4f, -0.8f, 0.45f});
}

Float SnapValue(const Float value, const Float step)
{
    return step > 0.0f ? std::round(value / step) * step : value;
}

struct DrawnEntity3D
{
    EntityId id{NO_ENTITY};
    SpatialTransform world;
    std::optional<ImVec2> screen;
    std::optional<PrimitiveInfo> primitive;
};

void FrameBounds(ViewportState &viewport, const Vector3 &min, const Vector3 &max)
{
    const Vector3 center = Scale(Add(min, max), 0.5f);
    const Float radius = std::max(Length(Subtract(max, min)) * 0.5f, 1.0f);
    viewport.orbitTarget = ToArray(center);
    viewport.orbitDistance = std::clamp(radius / std::tan(FIELD_OF_VIEW * 0.5f) * 1.1f, MIN_DISTANCE, MAX_DISTANCE);
}

void IncludeEntityBounds(const DrawnEntity3D &item, Vector3 &min, Vector3 &max)
{
    Vector3 half{0.5f, 0.5f, 0.5f};
    if (item.primitive)
    {
        half = Scale(Multiply(item.primitive->size, item.world.scale), 0.5f);
    }
    const Float reach = Length(half);
    min = {std::min(min.x, item.world.position.x - reach), std::min(min.y, item.world.position.y - reach), std::min(min.z, item.world.position.z - reach)};
    max = {std::max(max.x, item.world.position.x + reach), std::max(max.y, item.world.position.y + reach), std::max(max.z, item.world.position.z + reach)};
}

EntityId CreateConfigured(EditorState &state, const std::string &name, const Vector3 &position, const Quaternion &rotation, const std::vector<std::string> &components, const std::function<void(EditorEntity &)> &configure)
{
    RecordUndo(state, "Create " + name);
    const EntityId id = CreateEntity(state.scene, MakeUniqueName(state.scene, name, NO_ENTITY), NO_ENTITY);
    EditorEntity &entity = *FindEntity(state.scene, id);
    if (const auto *transform = state.registry.Find(TRANSFORM_COMPONENT_NAME))
    {
        auto *component = AddComponent(entity, *transform);
        WriteFloats<3>(*component, *transform, "localPosition", ToArray(position));
        WriteFloats<4>(*component, *transform, "localRotation", {rotation.x, rotation.y, rotation.z, rotation.w});
    }
    for (const auto &component_name : components)
    {
        if (const auto *component_template = state.registry.Find(component_name))
        {
            AddComponent(entity, *component_template);
        }
        else
        {
            EDITOR_LOG(state, LogLevel::WARNING, "No " + component_name + " component template: add the engine's template folders in Templates > Template Folders");
        }
    }
    configure(entity);
    Select(state, id);
    MarkDirty(state);
    return id;
}

void ConfigureComponent(EditorState &state, EditorEntity &entity, const Char *component_name, const std::function<void(ComponentInstance &, const ComponentTemplate &)> &configure)
{
    auto *component = FindComponent(entity, component_name);
    const auto *component_template = state.registry.Find(component_name);
    if (component && component_template && component->data.size() == component_template->size)
    {
        configure(*component, *component_template);
    }
}
} // namespace

Bool SceneLooks3D(const EditorState &state)
{
    for (const auto &[id, entity] : state.scene.entities)
    {
        for (const auto &component : entity.components)
        {
            const std::string &name = component.templateName;
            if (name == "PerspectiveCamera" || name == "MeshPrimitive" || name == "Mesh" || name == "DirectionalLight" || name == "CharacterController" || name == "Rigidbody")
            {
                return true;
            }
        }
    }
    return false;
}

Int32 FitCollidersToShapes(EditorState &state)
{
    std::vector<EntityId> ids;
    if (state.selection != NO_ENTITY)
    {
        ids.push_back(state.selection);
    }
    ids.insert(ids.end(), state.extraSelection.begin(), state.extraSelection.end());
    const auto *rigidbody_template = state.registry.Find("Rigidbody");
    if (!rigidbody_template)
    {
        return 0;
    }
    Int32 fitted = 0;
    for (const EntityId id : ids)
    {
        EditorEntity *entity = FindEntity(state.scene, id);
        const std::optional<PrimitiveInfo> primitive = entity ? ReadPrimitive(state, *entity) : std::nullopt;
        if (!primitive)
        {
            continue;
        }
        if (fitted == 0)
        {
            RecordUndo(state, "Fit Collider to Shape");
        }
        const auto shape = graphics::ToPrimitiveShape(primitive->shape);
        std::array<Float, 3> size = ToArray(primitive->size);
        if (const auto *transform_template = state.registry.Find(TRANSFORM_COMPONENT_NAME))
        {
            if (const auto *transform = FindComponent(*entity, TRANSFORM_COMPONENT_NAME); transform && transform->data.size() == transform_template->size)
            {
                const std::array<Float, 3> scale = ReadFloats<3>(*transform, *transform_template, "localScale").value_or(std::array<Float, 3>{1.0f, 1.0f, 1.0f});
                for (Int32 i = 0; i < 3; ++i)
                {
                    size[i] *= std::abs(scale[i]);
                }
            }
        }
        if (!FindComponent(*entity, "Rigidbody"))
        {
            AddComponent(*entity, *rigidbody_template);
            ConfigureComponent(state, *entity, "Rigidbody", [](ComponentInstance &component, const ComponentTemplate &component_template)
            {
                WriteScalar<Int8>(component, component_template, "bodyType", 0);
            });
        }
        const Char *collider = shape == graphics::PrimitiveShape::Sphere ? "SphereCollider" : (shape == graphics::PrimitiveShape::Capsule ? "CapsuleCollider" : "BoxCollider");
        for (const Char *other : {"BoxCollider", "SphereCollider", "CapsuleCollider"})
        {
            if (std::string(other) != collider)
            {
                RemoveComponent(*entity, other);
            }
        }
        if (!FindComponent(*entity, collider))
        {
            if (const auto *collider_template = state.registry.Find(collider))
            {
                AddComponent(*entity, *collider_template);
            }
        }
        ConfigureComponent(state, *entity, collider, [&](ComponentInstance &component, const ComponentTemplate &component_template)
        {
            if (shape == graphics::PrimitiveShape::Sphere)
            {
                WriteScalar<Float>(component, component_template, "radius", std::max({size[0], size[1], size[2]}) * 0.5f);
            }
            else if (shape == graphics::PrimitiveShape::Capsule)
            {
                const Float radius = (size[0] + size[2]) * 0.25f;
                WriteScalar<Float>(component, component_template, "radius", radius);
                WriteScalar<Float>(component, component_template, "height", std::max(0.0f, size[1] - 2.0f * radius));
            }
            else
            {
                const Float height = shape == graphics::PrimitiveShape::Plane ? 0.1f : size[1];
                WriteFloats<3>(component, component_template, "halfExtents", {size[0] * 0.5f, height * 0.5f, size[2] * 0.5f});
            }
        });
        ++fitted;
    }
    if (fitted > 0)
    {
        MarkDirty(state);
    }
    return fitted;
}

void DrawCreate3DMenuItems(EditorState &state, UiState &ui)
{
    const Vector3 focus{SnapValue(ui.viewport.orbitTarget[0], 1.0f), 0.0f, SnapValue(ui.viewport.orbitTarget[2], 1.0f)};
    static const std::array<const Char *, 6> SHAPES = {"Cube", "Sphere", "Cylinder", "Capsule", "Plane", "Cone"};
    if (ImGui::BeginMenu("3D Object"))
    {
        for (Int32 shape = 0; shape < static_cast<Int32>(SHAPES.size()); ++shape)
        {
            if (ImGui::MenuItem(SHAPES[shape]))
            {
                const Bool is_plane = shape == static_cast<Int32>(graphics::PrimitiveShape::Plane);
                const Vector3 position{focus.x, is_plane ? 0.0f : 0.5f, focus.z};
                CreateConfigured(state, SHAPES[shape], position, Quaternion{}, {"MeshPrimitive"}, [&](EditorEntity &entity)
                {
                    ConfigureComponent(state, entity, "MeshPrimitive", [&](ComponentInstance &component, const ComponentTemplate &component_template)
                    {
                        WriteScalar<Int32>(component, component_template, "shape", shape);
                        WriteFloats<3>(component, component_template, "size", is_plane ? std::array<Float, 3>{10.0f, 1.0f, 10.0f} : std::array<Float, 3>{1.0f, 1.0f, 1.0f});
                        WriteFloats<4>(component, component_template, "color", {0.8f, 0.8f, 0.8f, 1.0f});
                    });
                });
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Light"))
    {
        if (ImGui::MenuItem("Directional Light"))
        {
            CreateConfigured(state, "Sun", {focus.x, 6.0f, focus.z}, LookRotation({-0.4f, -0.8f, 0.45f}), {"DirectionalLight"}, [&](EditorEntity &entity)
            {
                ConfigureComponent(state, entity, "DirectionalLight", [](ComponentInstance &component, const ComponentTemplate &component_template)
                {
                    WriteFloats<3>(component, component_template, "diffuse", {3.0f, 2.9f, 2.7f});
                    WriteFloats<3>(component, component_template, "specular", {1.0f, 1.0f, 1.0f});
                    WriteFloats<3>(component, component_template, "ambient", {0.3f, 0.3f, 0.35f});
                });
            });
        }
        if (ImGui::MenuItem("Point Light"))
        {
            CreateConfigured(state, "Point Light", {focus.x, 2.0f, focus.z}, Quaternion{}, {"PointLight"}, [&](EditorEntity &entity)
            {
                ConfigureComponent(state, entity, "PointLight", [](ComponentInstance &component, const ComponentTemplate &component_template)
                {
                    WriteFloats<3>(component, component_template, "diffuse", {4.0f, 3.5f, 3.0f});
                    WriteFloats<3>(component, component_template, "specular", {1.0f, 1.0f, 1.0f});
                    WriteScalar<Float>(component, component_template, "constant", 1.0f);
                    WriteScalar<Float>(component, component_template, "linear", 0.09f);
                    WriteScalar<Float>(component, component_template, "quadratic", 0.032f);
                    WriteScalar<Float>(component, component_template, "range", 10.0f);
                });
            });
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Camera (Perspective)"))
    {
        const Vector3 eye{focus.x, 6.0f, focus.z - 10.0f};
        CreateConfigured(state, "Camera", eye, LookRotation(Subtract(focus, eye)), {"PerspectiveCamera"}, [&](EditorEntity &entity)
        {
            ConfigureComponent(state, entity, "PerspectiveCamera", [](ComponentInstance &component, const ComponentTemplate &component_template)
            {
                WriteScalar<Float>(component, component_template, "zNear", 0.1f);
                WriteScalar<Float>(component, component_template, "zFar", 500.0f);
                WriteScalar<Float>(component, component_template, "yFOVDegrees", 60.0f);
                WriteScalar<Float>(component, component_template, "aspectRatio", 16.0f / 9.0f);
            });
        });
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Fit Collider to Shape", nullptr, false, state.selection != NO_ENTITY))
    {
        const Int32 fitted = FitCollidersToShapes(state);
        EDITOR_LOG(state, fitted > 0 ? LogLevel::INFO : LogLevel::WARNING, fitted > 0 ? "Fitted a static body and collider to " + std::to_string(fitted) + " shape(s)" : "Select entities with a MeshPrimitive to fit a collider to");
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Gives the selected MeshPrimitive entities a Rigidbody (static when new) and the collider\nthat matches the shape and size: BoxCollider, SphereCollider or CapsuleCollider");
    }
}

void DrawViewport3D(EditorState &state, UiState &ui, const ImVec2 &origin, const ImVec2 &size, const Bool hovered, const Bool active)
{
    ViewportState &viewport = ui.viewport;
    ImGuiIO &io = ImGui::GetIO();

    // Camera controls: right drag orbits, middle drag pans, wheel zooms, right + WASD/QE flies
    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2.0f))
    {
        viewport.orbitYaw += io.MouseDelta.x * 0.008f;
        viewport.orbitPitch = std::clamp(viewport.orbitPitch + io.MouseDelta.y * 0.008f, -MAX_PITCH, MAX_PITCH);
    }
    Camera3D camera = MakeCamera(viewport, origin, size);
    if (active && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f) || (io.KeyAlt && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))))
    {
        const Float units = viewport.orbitDistance / camera.focal;
        const Vector3 pan = Add(Scale(camera.right, -io.MouseDelta.x * units), Scale(camera.up, io.MouseDelta.y * units));
        viewport.orbitTarget = ToArray(Add(ToVector(viewport.orbitTarget), pan));
    }
    if (hovered && io.MouseWheel != 0.0f)
    {
        viewport.orbitDistance = std::clamp(viewport.orbitDistance * std::pow(0.87f, io.MouseWheel), MIN_DISTANCE, MAX_DISTANCE);
    }
    if (active && ImGui::IsMouseDown(ImGuiMouseButton_Right) && !io.WantTextInput)
    {
        const Vector3 level_forward = Normalized({camera.forward.x, 0.0f, camera.forward.z});
        Vector3 move;
        move = ImGui::IsKeyDown(ImGuiKey_W) ? Add(move, level_forward) : move;
        move = ImGui::IsKeyDown(ImGuiKey_S) ? Subtract(move, level_forward) : move;
        move = ImGui::IsKeyDown(ImGuiKey_D) ? Add(move, camera.right) : move;
        move = ImGui::IsKeyDown(ImGuiKey_A) ? Subtract(move, camera.right) : move;
        move = ImGui::IsKeyDown(ImGuiKey_E) ? Add(move, {0.0f, 1.0f, 0.0f}) : move;
        move = ImGui::IsKeyDown(ImGuiKey_Q) ? Subtract(move, {0.0f, 1.0f, 0.0f}) : move;
        const Float speed = std::max(viewport.orbitDistance, 2.0f) * (io.KeyShift ? 2.5f : 0.8f) * io.DeltaTime;
        viewport.orbitTarget = ToArray(Add(ToVector(viewport.orbitTarget), Scale(move, speed)));
    }
    camera = MakeCamera(viewport, origin, size);

    std::vector<DrawnEntity3D> drawn;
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
            DrawnEntity3D item;
            item.id = id;
            item.world = ComputeWorldTransform(state.scene, state.registry, id);
            item.screen = camera.Project(item.world.position);
            item.primitive = ReadPrimitive(state, entity);
            drawn.push_back(item);
        }
    };
    collect();

    constexpr Int32 LAYOUT_SETTLE_FRAMES = 3;
    if ((viewport.requestFrameAll && ImGui::GetFrameCount() > LAYOUT_SETTLE_FRAMES) || (hovered && ImGui::IsKeyPressed(ImGuiKey_Home)))
    {
        viewport.requestFrameAll = false;
        if (!drawn.empty())
        {
            Vector3 min{std::numeric_limits<Float>::max(), std::numeric_limits<Float>::max(), std::numeric_limits<Float>::max()};
            Vector3 max = Scale(min, -1.0f);
            Bool included = false;
            for (const auto &item : drawn)
            {
                const EditorEntity &entity = state.scene.entities.at(item.id);
                if (FindComponent(entity, "DirectionalLight") || FindComponent(entity, "Sky"))
                {
                    continue;
                }
                IncludeEntityBounds(item, min, max);
                included = true;
            }
            if (!included)
            {
                for (const auto &item : drawn)
                {
                    IncludeEntityBounds(item, min, max);
                }
            }
            FrameBounds(viewport, min, max);
        }
    }
    if (viewport.requestFrameSelection || (hovered && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F) && !ImGui::IsMouseDown(ImGuiMouseButton_Right)))
    {
        viewport.requestFrameSelection = false;
        for (const auto &item : drawn)
        {
            if (item.id == state.selection)
            {
                Vector3 min{std::numeric_limits<Float>::max(), std::numeric_limits<Float>::max(), std::numeric_limits<Float>::max()};
                Vector3 max = Scale(min, -1.0f);
                IncludeEntityBounds(item, min, max);
                FrameBounds(viewport, min, max);
                viewport.orbitDistance = std::max(viewport.orbitDistance, 4.0f);
            }
        }
    }
    camera = MakeCamera(viewport, origin, size);
    collect();

    // Prefabs dropped from the Assets panel land on the ground (y = 0) under the cursor
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(ASSET_PAYLOAD))
        {
            AssetDrag drag;
            std::memcpy(&drag, payload->Data, std::min(sizeof(drag), static_cast<size_t>(payload->DataSize)));
            const std::string reference = drag.reference;
            const auto hit = IntersectLevelPlane(camera, io.MousePos, 0.0f);
            const Float step = viewport.snap > 0.0f ? viewport.snap : 0.5f;
            if (hit && reference.size() > std::strlen(PREFAB_EXTENSION) &&
                reference.compare(reference.size() - std::strlen(PREFAB_EXTENSION), std::strlen(PREFAB_EXTENSION), PREFAB_EXTENSION) == 0)
            {
                const EntityId id = PlacePrefab(state, reference, 0.0f, 0.0f);
                if (id != NO_ENTITY)
                {
                    const auto local = ReadLocalTransform(*FindEntity(state.scene, id), state.registry);
                    WriteWorldPosition(state.scene, state.registry, id, {SnapValue(hit->x, step), local ? local->position.y : 0.0f, SnapValue(hit->z, step)});
                }
            }
            else if (hit)
            {
                EDITOR_LOG(state, LogLevel::WARNING, "The 3D view places prefabs; switch the Scene view to 2D to place sprites");
            }
        }
        ImGui::EndDragDropTarget();
    }

    std::vector<Face> faces;
    const Vector3 light_direction = FindLightDirection(state);
    for (const auto &item : drawn)
    {
        if (item.primitive)
        {
            CollectPrimitiveFaces(camera, item.id, item.world, *item.primitive, light_direction, faces);
        }
    }
    std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) { return a.depth > b.depth; });

    const DrawnEntity3D *selected = nullptr;
    for (const auto &item : drawn)
    {
        if (item.id == state.selection)
        {
            selected = &item;
        }
    }
    const Float gizmo_length = selected ? std::max(camera.ToView(selected->world.position).z, NEAR_PLANE) * GIZMO_SCREEN_FRACTION * size.y / camera.focal * 2.0f : 1.0f;
    std::array<std::optional<ImVec2>, 3> axis_ends;
    if (selected)
    {
        for (Int32 axis = 0; axis < 3; ++axis)
        {
            axis_ends[axis] = camera.Project(Add(selected->world.position, Scale(AxisVector(axis), gizmo_length)));
        }
    }

    constexpr Float CLICK_SLOP_SQUARED = 16.0f;
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < CLICK_SLOP_SQUARED)
    {
        const auto hit = IntersectLevelPlane(camera, io.MousePos, 0.0f).value_or(ToVector(viewport.orbitTarget));
        viewport.contextX = hit.x;
        viewport.contextY = hit.y;
        viewport.contextZ = hit.z;
        ImGui::OpenPopup("SceneContextMenu");
    }

    if (hovered && !io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        Int32 axis = -1;
        EntityId picked = NO_ENTITY;
        if (selected && selected->screen)
        {
            for (Int32 candidate = 0; candidate < 3; ++candidate)
            {
                if (axis_ends[candidate] && DistanceToSegment(io.MousePos, *selected->screen, *axis_ends[candidate]) < AXIS_PICK_DISTANCE)
                {
                    axis = candidate;
                    picked = selected->id;
                }
            }
        }
        if (picked == NO_ENTITY)
        {
            Float best = PICK_RADIUS * PICK_RADIUS;
            for (const auto &item : drawn)
            {
                if (!item.screen || item.primitive)
                {
                    continue;
                }
                const Float dx = io.MousePos.x - item.screen->x, dy = io.MousePos.y - item.screen->y;
                if (dx * dx + dy * dy <= best)
                {
                    best = dx * dx + dy * dy;
                    picked = item.id;
                }
            }
        }
        for (auto face = faces.rbegin(); face != faces.rend() && picked == NO_ENTITY; ++face)
        {
            if (FaceContains(*face, io.MousePos))
            {
                picked = face->entity;
            }
        }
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
            ToggleSelected(state, picked);
            ToggleSelected(state, picked);
        }
        viewport.isDraggingEntity = picked != NO_ENTITY;
        viewport.dragAxis = axis;
        viewport.dragGroup3D.clear();
        if (viewport.isDraggingEntity)
        {
            const auto world = ComputeWorldTransform(state.scene, state.registry, picked);
            viewport.dragStart3D = ToArray(world.position);
            viewport.dragStartMouseX = io.MousePos.x;
            viewport.dragStartMouseY = io.MousePos.y;
            const auto grab = IntersectLevelPlane(camera, io.MousePos, world.position.y);
            viewport.dragGrabOffset = ToArray(grab ? Subtract(world.position, *grab) : Vector3{});
            for (const auto id : GetSelectedRoots(state))
            {
                if (id != picked && !IsAncestor(state.scene, id, picked) && !IsAncestor(state.scene, picked, id))
                {
                    viewport.dragGroup3D.push_back({id, ToArray(ComputeWorldTransform(state.scene, state.registry, id).position)});
                }
            }
        }
    }

    if (viewport.isDraggingEntity && active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f))
    {
        if (auto *entity = FindEntity(state.scene, state.selection))
        {
            const Vector3 start = ToVector(viewport.dragStart3D);
            Vector3 target = start;
            const Float step = io.KeyCtrl ? 1.0f : viewport.snap;
            if (viewport.dragAxis >= 0)
            {
                const auto start_screen = camera.Project(start);
                const auto end_screen = camera.Project(Add(start, AxisVector(viewport.dragAxis)));
                if (start_screen && end_screen)
                {
                    const ImVec2 axis_screen{end_screen->x - start_screen->x, end_screen->y - start_screen->y};
                    const Float pixels_per_unit_squared = axis_screen.x * axis_screen.x + axis_screen.y * axis_screen.y;
                    if (pixels_per_unit_squared > 1e-4f)
                    {
                        const Float units = ((io.MousePos.x - viewport.dragStartMouseX) * axis_screen.x + (io.MousePos.y - viewport.dragStartMouseY) * axis_screen.y) / pixels_per_unit_squared;
                        const Float moved = SnapValue(Component(start, viewport.dragAxis) + units, step);
                        target = viewport.dragAxis == 0 ? Vector3{moved, start.y, start.z} : (viewport.dragAxis == 1 ? Vector3{start.x, moved, start.z} : Vector3{start.x, start.y, moved});
                    }
                }
            }
            else if (const auto hit = IntersectLevelPlane(camera, io.MousePos, start.y))
            {
                const Vector3 moved = Add(*hit, ToVector(viewport.dragGrabOffset));
                target = {SnapValue(moved.x, step), start.y, SnapValue(moved.z, step)};
            }
            BeginContinuousEdit(state, viewport.dragGroup3D.empty() ? "Move " + entity->name : "Move " + std::to_string(viewport.dragGroup3D.size() + 1) + " entities");
            Bool changed = WriteWorldPosition(state.scene, state.registry, entity->id, target);
            const Vector3 delta = Subtract(target, start);
            for (const auto &[id, other_start] : viewport.dragGroup3D)
            {
                changed |= WriteWorldPosition(state.scene, state.registry, id, Add(ToVector(other_start), delta));
            }
            if (changed)
            {
                MarkDirty(state);
            }
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        viewport.isDraggingEntity = false;
    }

    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    const ImVec2 end{origin.x + size.x, origin.y + size.y};
    draw_list->PushClipRect(origin, end, true);
    draw_list->AddRectFilled(origin, end, BACKGROUND_COLOR);
    if (viewport.showGrid)
    {
        DrawGrid3D(draw_list, camera, viewport);
    }
    for (const auto &face : faces)
    {
        if (face.count == 3)
        {
            draw_list->AddTriangleFilled(face.points[0], face.points[1], face.points[2], face.color);
        }
        else
        {
            draw_list->AddConvexPolyFilled(face.points.data(), face.count, face.color);
        }
    }

    std::vector<Line3D> lines;
    for (const auto &item : drawn)
    {
        const Bool is_selected = IsSelected(state, item.id);
        CollectGizmos(state, state.scene.entities.at(item.id), item.world, is_selected, viewport.showShapes, lines);
        if (is_selected && item.primitive)
        {
            AddBoxLines(item.world, {}, Scale(item.primitive->size, 0.5f), SELECTED_COLOR, 1.5f, lines);
        }
    }
    for (const auto &line : lines)
    {
        DrawLine3D(draw_list, camera, line);
    }
    for (const auto &item : drawn)
    {
        if (!item.screen)
        {
            continue;
        }
        const Bool is_selected = IsSelected(state, item.id);
        const EditorEntity &entity = state.scene.entities.at(item.id);
        if (!item.primitive || is_selected)
        {
            const Float radius = is_selected ? MARKER_RADIUS + 1.5f : MARKER_RADIUS;
            draw_list->AddCircleFilled(*item.screen, radius, is_selected ? SELECTED_COLOR : ENTITY_COLOR);
            draw_list->AddCircle(*item.screen, radius, IM_COL32(0, 0, 0, 160));
        }
        if ((viewport.showLabels && entity.parent == NO_ENTITY) || is_selected)
        {
            draw_list->AddText(ImVec2(item.screen->x + 8.0f, item.screen->y - 18.0f), is_selected ? SELECTED_COLOR : LABEL_COLOR, state.scene.entities.at(item.id).name.c_str());
        }
    }
    if (selected && selected->screen)
    {
        static const std::array<const Char *, 3> AXIS_NAMES = {"X", "Y", "Z"};
        for (Int32 axis = 0; axis < 3; ++axis)
        {
            if (!axis_ends[axis])
            {
                continue;
            }
            const Bool dragging = viewport.isDraggingEntity && viewport.dragAxis == axis;
            draw_list->AddLine(*selected->screen, *axis_ends[axis], AXIS_COLORS[axis], dragging ? 4.0f : 2.5f);
            draw_list->AddCircleFilled(*axis_ends[axis], 5.0f, AXIS_COLORS[axis]);
            draw_list->AddText(ImVec2(axis_ends[axis]->x + 6.0f, axis_ends[axis]->y - 8.0f), AXIS_COLORS[axis], AXIS_NAMES[axis]);
        }
    }

    char overlay[200];
    const auto ground = hovered ? IntersectLevelPlane(camera, io.MousePos, 0.0f) : std::nullopt;
    if (ground)
    {
        std::snprintf(overlay, sizeof(overlay), "3D   distance %.1f   ground %.2f, %.2f   %zu entities   %zu faces", viewport.orbitDistance, ground->x, ground->z, drawn.size(), faces.size());
    }
    else
    {
        std::snprintf(overlay, sizeof(overlay), "3D   distance %.1f   %zu entities   %zu faces", viewport.orbitDistance, drawn.size(), faces.size());
    }
    draw_list->AddText(ImVec2(origin.x + 8.0f, end.y - 22.0f), IM_COL32(200, 200, 200, 160), overlay);
    if (drawn.empty())
    {
        const Char *hint = "Add 3D objects with Entity > 3D Object, or right-drag to look around";
        const ImVec2 text_size = ImGui::CalcTextSize(hint);
        draw_list->AddText(ImVec2(origin.x + (size.x - text_size.x) * 0.5f, origin.y + (size.y - text_size.y) * 0.5f), IM_COL32(200, 200, 200, 120), hint);
    }
    draw_list->PopClipRect();
}
} // namespace editor
