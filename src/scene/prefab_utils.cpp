#include "prefab_utils.h"
#include "editor_scene_utils.h"

#include "compiled/warning_off.h"
#include <functional>
#include "compiled/warning_on.h"

namespace editor
{
EditorScene ExtractSubtree(const EditorScene &scene, const EntityId root)
{
    EditorScene result;
    std::function<void(EntityId, EntityId)> copy = [&](const EntityId source_id, const EntityId parent)
    {
        const auto *source = FindEntity(scene, source_id);
        if (!source)
        {
            return;
        }
        const EntityId id = CreateEntity(result, source->name, parent);
        result.entities[id].components = source->components;
        for (const auto child : source->children)
        {
            copy(child, id);
        }
    };
    copy(root, NO_ENTITY);
    return result;
}

EntityId InsertScene(EditorScene &scene, const EditorScene &source, const EntityId parent)
{
    EntityId first = NO_ENTITY;
    std::function<EntityId(EntityId, EntityId)> copy = [&](const EntityId source_id, const EntityId new_parent) -> EntityId
    {
        const auto *original = FindEntity(source, source_id);
        if (!original)
        {
            return NO_ENTITY;
        }
        const EntityId id = CreateEntity(scene, original->name, new_parent);
        scene.entities[id].components = original->components;
        for (const auto child : original->children)
        {
            copy(child, id);
        }
        return id;
    };
    for (const auto root : source.roots)
    {
        const EntityId id = copy(root, parent);
        if (first == NO_ENTITY)
        {
            first = id;
        }
    }
    return first;
}
} // namespace editor
