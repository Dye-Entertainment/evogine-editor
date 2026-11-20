#pragma once
#include "scene/editor_scene.h"

namespace editor
{
struct EditorState;
struct UiState;
struct ComponentTemplate;

Bool DrawComponentFields(
    EditorState &state, UiState &ui, const ComponentTemplate &component_template,
    ComponentInstance &component, const EntityId entity_id
);
} // namespace editor
