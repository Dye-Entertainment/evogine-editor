#include "editor_scene_utils.h"
#include "templates/component_template.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <functional>
#include <set>
#include "compiled/warning_on.h"

namespace editor
{
EditorEntity *FindEntity(EditorScene &scene, const EntityId id)
{
    const auto it = scene.entities.find(id);
    return it == scene.entities.end() ? nullptr : &it->second;
}

const EditorEntity *FindEntity(const EditorScene &scene, const EntityId id)
{
    const auto it = scene.entities.find(id);
    return it == scene.entities.end() ? nullptr : &it->second;
}

std::vector<EntityId> &GetSiblingList(EditorScene &scene, const EntityId parent)
{
    if (auto *parent_entity = FindEntity(scene, parent))
    {
        return parent_entity->children;
    }
    return scene.roots;
}

std::string MakeUniqueName(const EditorScene &scene, const std::string &base, const EntityId parent)
{
    std::set<std::string> used;
    for (const auto &[id, entity] : scene.entities)
    {
        if (entity.parent == parent)
        {
            used.insert(entity.name);
        }
    }
    if (!used.count(base))
    {
        return base;
    }
    for (UInt32 index = 1;; ++index)
    {
        std::string candidate = base + " (" + std::to_string(index) + ")";
        if (!used.count(candidate))
        {
            return candidate;
        }
    }
}

EntityId CreateEntity(EditorScene &scene, const std::string &name, const EntityId parent)
{
    const EntityId resolved_parent = FindEntity(scene, parent) ? parent : NO_ENTITY;
    EditorEntity entity;
    entity.id = scene.nextId++;
    entity.name = name;
    entity.parent = resolved_parent;
    scene.entities[entity.id] = entity;
    GetSiblingList(scene, resolved_parent).push_back(entity.id);
    return entity.id;
}

void DestroyEntity(EditorScene &scene, const EntityId id)
{
    auto *entity = FindEntity(scene, id);
    if (!entity)
    {
        return;
    }
    const auto children = entity->children;
    for (const auto child : children)
    {
        DestroyEntity(scene, child);
    }
    auto &siblings = GetSiblingList(scene, entity->parent);
    siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
    scene.entities.erase(id);
}

Bool IsAncestor(const EditorScene &scene, const EntityId ancestor, const EntityId entity)
{
    const EditorEntity *current = FindEntity(scene, entity);
    size_t remaining_steps = scene.entities.size() + 1;
    while (current && current->parent != NO_ENTITY && remaining_steps-- > 0)
    {
        if (current->parent == ancestor)
        {
            return true;
        }
        current = FindEntity(scene, current->parent);
    }
    return false;
}

Bool Reparent(
    EditorScene &scene, const EntityId id, const EntityId new_parent, const Int64 insert_index
)
{
    auto *entity = FindEntity(scene, id);
    if (!entity || id == new_parent || IsAncestor(scene, id, new_parent))
    {
        return false;
    }
    const EntityId resolved_parent = FindEntity(scene, new_parent) ? new_parent : NO_ENTITY;

    auto &old_siblings = GetSiblingList(scene, entity->parent);
    const auto old_position = std::find(old_siblings.begin(), old_siblings.end(), id);
    Int64 adjusted_index = insert_index;
    if (old_position != old_siblings.end())
    {
        if (entity->parent == resolved_parent && insert_index >= 0 &&
            std::distance(old_siblings.begin(), old_position) < insert_index)
        {
            --adjusted_index;
        }
        old_siblings.erase(old_position);
    }

    entity->parent = resolved_parent;
    auto &new_siblings = GetSiblingList(scene, resolved_parent);
    if (adjusted_index < 0 || adjusted_index > static_cast<Int64>(new_siblings.size()))
    {
        new_siblings.push_back(id);
    }
    else
    {
        new_siblings.insert(new_siblings.begin() + adjusted_index, id);
    }
    return true;
}

EntityId DuplicateEntity(EditorScene &scene, const EntityId id)
{
    const auto *source = FindEntity(scene, id);
    if (!source)
    {
        return NO_ENTITY;
    }

    std::function<EntityId(EntityId, EntityId)> clone = [&](const EntityId source_id,
                                                             const EntityId parent) -> EntityId
    {
        const EditorEntity original = scene.entities[source_id];
        const EntityId copy_id = CreateEntity(scene, original.name, parent);
        scene.entities[copy_id].components = original.components;
        for (const auto child : original.children)
        {
            clone(child, copy_id);
        }
        return copy_id;
    };

    const EntityId parent = source->parent;
    const std::string name = MakeUniqueName(scene, source->name, parent);
    const EntityId copy = clone(id, parent);
    scene.entities[copy].name = name;

    auto &siblings = GetSiblingList(scene, parent);
    siblings.erase(std::remove(siblings.begin(), siblings.end(), copy), siblings.end());
    const auto source_position = std::find(siblings.begin(), siblings.end(), id);
    siblings.insert(
        source_position == siblings.end() ? siblings.end() : source_position + 1, copy
    );
    return copy;
}

std::vector<EntityId> CollectPreOrder(const EditorScene &scene)
{
    std::vector<EntityId> order;
    std::function<void(EntityId)> visit = [&](const EntityId id)
    {
        const auto *entity = FindEntity(scene, id);
        if (!entity)
        {
            return;
        }
        order.push_back(id);
        for (const auto child : entity->children)
        {
            visit(child);
        }
    };
    for (const auto root : scene.roots)
    {
        visit(root);
    }
    return order;
}

ComponentInstance *FindComponent(EditorEntity &entity, const std::string &template_name)
{
    const auto it = std::find_if(
        entity.components.begin(), entity.components.end(),
        [&template_name](const ComponentInstance &component)
        { return component.templateName == template_name; }
    );
    return it == entity.components.end() ? nullptr : &*it;
}

const ComponentInstance *
FindComponent(const EditorEntity &entity, const std::string &template_name)
{
    const auto it = std::find_if(
        entity.components.begin(), entity.components.end(),
        [&template_name](const ComponentInstance &component)
        { return component.templateName == template_name; }
    );
    return it == entity.components.end() ? nullptr : &*it;
}

ComponentInstance *AddComponent(EditorEntity &entity, const ComponentTemplate &component_template)
{
    if (auto *existing = FindComponent(entity, component_template.name))
    {
        return existing;
    }
    ComponentInstance component;
    component.templateName = component_template.name;
    component.data = component_template.defaultData;
    entity.components.push_back(std::move(component));
    return &entity.components.back();
}

void RemoveComponent(EditorEntity &entity, const std::string &template_name)
{
    entity.components.erase(
        std::remove_if(
            entity.components.begin(), entity.components.end(),
            [&template_name](const ComponentInstance &component)
            { return component.templateName == template_name; }
        ),
        entity.components.end()
    );
}

void ResetComponent(ComponentInstance &component, const ComponentTemplate &component_template)
{
    component.data = component_template.defaultData;
    component.orphanedValues = nlohmann::json::object();
    component.templateMissing = false;
}
} // namespace editor
