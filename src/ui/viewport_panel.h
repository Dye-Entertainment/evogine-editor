#pragma once
#include "state/play_utils.h"

#include "compiled/warning_off.h"
#include <optional>
#include <utility>
#include "compiled/warning_on.h"

namespace editor
{
struct EditorState;
struct UiState;

void DrawViewportPanel(EditorState &state, UiState &ui);

// The placeholder values for Play (see play_utils.h): the scene, its Tiled map and, with a point
// in scene units, where that point lies on the map
PlayValues GetPlayValues(const EditorState &state, const std::optional<std::pair<Float, Float>> &scene_point);
} // namespace editor
