#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <imgui.h>
#include "compiled/warning_on.h"

namespace editor
{
struct EditorState;
struct UiState;

// A scene with a perspective camera or 3D shapes opens in the 3D view
[[nodiscard]]
Bool SceneLooks3D(const EditorState &state);

// The Scene view as a perspective view of the X/Y/Z world, drawn into the canvas at origin/size
void DrawViewport3D(EditorState &state, UiState &ui, const ImVec2 &origin, const ImVec2 &size, Bool hovered, Bool active);

// Entity > 3D Object / Light / Camera items; new entities land at the 3D view's focus point
void DrawCreate3DMenuItems(EditorState &state, UiState &ui);
Int32 FitCollidersToShapes(EditorState &state);
} // namespace editor
