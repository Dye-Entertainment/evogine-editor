#pragma once
#include "editor_scene.h"

#include "compiled/warning_off.h"
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
class TemplateRegistry;
struct ComponentTemplate;

EditorEntity *FindEntity(EditorScene &scene, const EntityId id);
const EditorEntity *FindEntity(const EditorScene &scene, const EntityId id);
EntityId CreateEntity(EditorScene &scene, const std::string &name, const EntityId parent);
void DestroyEntity(EditorScene &scene, const EntityId id);
Bool IsAncestor(const EditorScene &scene, const EntityId ancestor, const EntityId entity);
Bool Reparent(
    EditorScene &scene, const EntityId id, const EntityId new_parent, const Int64 insert_index
);
EntityId DuplicateEntity(EditorScene &scene, const EntityId id);
std::vector<EntityId> &GetSiblingList(EditorScene &scene, const EntityId parent);
std::vector<EntityId> CollectPreOrder(const EditorScene &scene);
std::string MakeUniqueName(const EditorScene &scene, const std::string &base, const EntityId parent);

ComponentInstance *FindComponent(EditorEntity &entity, const std::string &template_name);
const ComponentInstance *
FindComponent(const EditorEntity &entity, const std::string &template_name);
ComponentInstance *AddComponent(EditorEntity &entity, const ComponentTemplate &component_template);
void RemoveComponent(EditorEntity &entity, const std::string &template_name);
void ResetComponent(ComponentInstance &component, const ComponentTemplate &component_template);
} // namespace editor
