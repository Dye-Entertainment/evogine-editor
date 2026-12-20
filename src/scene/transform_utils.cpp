#include "transform_utils.h"
#include "editor_scene_utils.h"
#include "templates/component_template_utils.h"
#include "templates/template_registry.h"

#include "compiled/warning_off.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Float DEGREES_TO_RADIANS = 3.14159265358979323846f / 180.0f;

const FieldTemplate *
FindTypedField(const ComponentTemplate &component_template, const Char *name, const FieldKind kind)
{
    const auto *field = FindField(component_template, name);
    return field && field->type.kind == kind && field->arrayCount == 1 ? field : nullptr;
}

template <typename T>
void ReadField(const ComponentInstance &component, const FieldTemplate *field, T &value)
{
    if (field && field->offset + sizeof(T) <= component.data.size())
    {
        std::memcpy(&value, component.data.data() + field->offset, sizeof(T));
    }
}
} // namespace

Quaternion Multiply(const Quaternion &left, const Quaternion &right)
{
    return {
        left.w * right.x + left.x * right.w + left.y * right.z - left.z * right.y,
        left.w * right.y - left.x * right.z + left.y * right.w + left.z * right.x,
        left.w * right.z + left.x * right.y - left.y * right.x + left.z * right.w,
        left.w * right.w - left.x * right.x - left.y * right.y - left.z * right.z,
    };
}

Quaternion Conjugate(const Quaternion &quaternion)
{
    return {-quaternion.x, -quaternion.y, -quaternion.z, quaternion.w};
}

Quaternion Normalize(const Quaternion &quaternion)
{
    const Float length = std::sqrt(
        quaternion.x * quaternion.x + quaternion.y * quaternion.y + quaternion.z * quaternion.z +
        quaternion.w * quaternion.w
    );
    if (length <= 1e-8f)
    {
        return {};
    }
    return {quaternion.x / length, quaternion.y / length, quaternion.z / length, quaternion.w / length};
}

Vector3 Rotate(const Quaternion &quaternion, const Vector3 &vector)
{
    const Quaternion normalized = Normalize(quaternion);
    const Quaternion result = Multiply(
        Multiply(normalized, Quaternion{vector.x, vector.y, vector.z, 0.0f}), Conjugate(normalized)
    );
    return {result.x, result.y, result.z};
}

Vector3 QuaternionToEulerDegrees(const Quaternion &quaternion)
{
    const Quaternion q = Normalize(quaternion);
    const Float sin_x = 2.0f * (q.w * q.x + q.y * q.z);
    const Float cos_x = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
    const Float sin_y = std::clamp(2.0f * (q.w * q.y - q.z * q.x), -1.0f, 1.0f);
    const Float sin_z = 2.0f * (q.w * q.z + q.x * q.y);
    const Float cos_z = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    return {
        std::atan2(sin_x, cos_x) / DEGREES_TO_RADIANS,
        std::asin(sin_y) / DEGREES_TO_RADIANS,
        std::atan2(sin_z, cos_z) / DEGREES_TO_RADIANS,
    };
}

Quaternion EulerDegreesToQuaternion(const Vector3 &euler_degrees)
{
    const Float half_x = euler_degrees.x * DEGREES_TO_RADIANS * 0.5f;
    const Float half_y = euler_degrees.y * DEGREES_TO_RADIANS * 0.5f;
    const Float half_z = euler_degrees.z * DEGREES_TO_RADIANS * 0.5f;
    const Float cx = std::cos(half_x), sx = std::sin(half_x);
    const Float cy = std::cos(half_y), sy = std::sin(half_y);
    const Float cz = std::cos(half_z), sz = std::sin(half_z);
    return {
        sx * cy * cz - cx * sy * sz,
        cx * sy * cz + sx * cy * sz,
        cx * cy * sz - sx * sy * cz,
        cx * cy * cz + sx * sy * sz,
    };
}

Bool HasTransform(const EditorEntity &entity, const TemplateRegistry &registry)
{
    return ReadLocalTransform(entity, registry).has_value();
}

std::optional<SpatialTransform>
ReadLocalTransform(const EditorEntity &entity, const TemplateRegistry &registry)
{
    const auto *component = FindComponent(entity, TRANSFORM_COMPONENT_NAME);
    const auto *component_template = registry.Find(TRANSFORM_COMPONENT_NAME);
    if (!component || !component_template || component->templateMissing ||
        component->data.size() != component_template->size)
    {
        return std::nullopt;
    }
    SpatialTransform transform;
    ReadField(*component, FindTypedField(*component_template, "localPosition", FieldKind::FVEC3), transform.position);
    ReadField(*component, FindTypedField(*component_template, "localRotation", FieldKind::QUAT), transform.rotation);
    ReadField(*component, FindTypedField(*component_template, "localScale", FieldKind::FVEC3), transform.scale);
    return transform;
}

Bool WriteLocalPosition(
    EditorEntity &entity, const TemplateRegistry &registry, const Vector3 &position
)
{
    auto *component = FindComponent(entity, TRANSFORM_COMPONENT_NAME);
    const auto *component_template = registry.Find(TRANSFORM_COMPONENT_NAME);
    if (!component || !component_template || component->data.size() != component_template->size)
    {
        return false;
    }
    const auto *field = FindTypedField(*component_template, "localPosition", FieldKind::FVEC3);
    if (!field)
    {
        return false;
    }
    std::memcpy(component->data.data() + field->offset, &position, sizeof(position));
    return true;
}

SpatialTransform
ComputeWorldTransform(const EditorScene &scene, const TemplateRegistry &registry, const EntityId id)
{
    std::vector<const EditorEntity *> chain;
    const EditorEntity *current = FindEntity(scene, id);
    while (current && chain.size() <= scene.entities.size())
    {
        chain.push_back(current);
        current = FindEntity(scene, current->parent);
    }

    SpatialTransform world;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
    {
        const auto local = ReadLocalTransform(**it, registry);
        if (!local)
        {
            continue;
        }
        const Vector3 scaled{
            local->position.x * world.scale.x, local->position.y * world.scale.y,
            local->position.z * world.scale.z
        };
        const Vector3 rotated = Rotate(world.rotation, scaled);
        world.position = {world.position.x + rotated.x, world.position.y + rotated.y, world.position.z + rotated.z};
        world.rotation = Normalize(Multiply(world.rotation, local->rotation));
        world.scale = {world.scale.x * local->scale.x, world.scale.y * local->scale.y, world.scale.z * local->scale.z};
    }
    return world;
}

Bool WriteWorldPosition(
    EditorScene &scene, const TemplateRegistry &registry, const EntityId id, const Vector3 &position
)
{
    auto *entity = FindEntity(scene, id);
    if (!entity)
    {
        return false;
    }
    const auto parent_world = ComputeWorldTransform(scene, registry, entity->parent);
    const Vector3 delta{
        position.x - parent_world.position.x, position.y - parent_world.position.y,
        position.z - parent_world.position.z
    };
    Vector3 local = Rotate(Conjugate(parent_world.rotation), delta);
    local.x = parent_world.scale.x != 0.0f ? local.x / parent_world.scale.x : local.x;
    local.y = parent_world.scale.y != 0.0f ? local.y / parent_world.scale.y : local.y;
    local.z = parent_world.scale.z != 0.0f ? local.z / parent_world.scale.z : local.z;
    return WriteLocalPosition(*entity, registry, local);
}
} // namespace editor
