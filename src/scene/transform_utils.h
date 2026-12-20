#pragma once
#include "editor_scene.h"

#include "compiled/warning_off.h"
#include <optional>
#include "compiled/warning_on.h"

namespace editor
{
class TemplateRegistry;

constexpr const Char *TRANSFORM_COMPONENT_NAME = "Transform";

struct Vector3
{
    Float x{0.0f};
    Float y{0.0f};
    Float z{0.0f};
};

struct Quaternion
{
    Float x{0.0f};
    Float y{0.0f};
    Float z{0.0f};
    Float w{1.0f};
};

struct SpatialTransform
{
    Vector3 position;
    Quaternion rotation;
    Vector3 scale{1.0f, 1.0f, 1.0f};
};

Quaternion Multiply(const Quaternion &left, const Quaternion &right);
Quaternion Conjugate(const Quaternion &quaternion);
Quaternion Normalize(const Quaternion &quaternion);
Vector3 Rotate(const Quaternion &quaternion, const Vector3 &vector);
Vector3 QuaternionToEulerDegrees(const Quaternion &quaternion);
Quaternion EulerDegreesToQuaternion(const Vector3 &euler_degrees);

Bool HasTransform(const EditorEntity &entity, const TemplateRegistry &registry);
std::optional<SpatialTransform>
ReadLocalTransform(const EditorEntity &entity, const TemplateRegistry &registry);
Bool WriteLocalPosition(
    EditorEntity &entity, const TemplateRegistry &registry, const Vector3 &position
);
// Moves the entity so its world position is 'position', through its parent's transform
Bool WriteWorldPosition(
    EditorScene &scene, const TemplateRegistry &registry, const EntityId id, const Vector3 &position
);
SpatialTransform
ComputeWorldTransform(const EditorScene &scene, const TemplateRegistry &registry, const EntityId id);
} // namespace editor
