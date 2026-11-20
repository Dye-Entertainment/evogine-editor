#pragma once
#include "scene/editor_scene.h"

namespace editor
{
struct EditorState;
struct UiState;

void DrawHierarchyPanel(EditorState &state, UiState &ui);
EntityId CreateEntityWithDefaults(EditorState &state, const EntityId parent);
void DeleteSelectedEntity(EditorState &state);
void DuplicateSelectedEntity(EditorState &state);
void BeginRename(EditorState &state, UiState &ui, const EntityId id);
} // namespace editor
