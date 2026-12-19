#pragma once
#include "editor_scene.h"

namespace editor
{
constexpr const Char *PREFAB_EXTENSION = ".prefab.json";

// A prefab is a scene file holding one entity tree: these copy a tree out of a scene (with ids
// starting over at 1) and back into another

// The entity and its descendants as a scene of their own, the entity as its only root
EditorScene ExtractSubtree(const EditorScene &scene, const EntityId root);
// Copies every entity of source into scene under parent (fresh ids, same order); the copy of the
// source's first root, or NO_ENTITY when it is empty
EntityId InsertScene(EditorScene &scene, const EditorScene &source, const EntityId parent);
} // namespace editor
