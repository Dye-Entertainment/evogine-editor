#pragma once
#include "ecs/core/game_application.h"
#include "platform/imgui_layer.h"
#include "state/editor_state.h"
#include "ui/editor_ui.h"

#include "compiled/warning_off.h"
#include <memory>
#include "compiled/warning_on.h"

namespace editor
{
class EditorApplication final : public GameApplication
{
  public:
    void Tick(const Double elapsed_seconds);
    void Destroy() override;

  protected:
    Bool DerrivedInitialize() override;
    Bool UpdateLoop(const Double elapsed_seconds) override;

  private:
    std::unique_ptr<EditorState> state;
    EditorUi ui;
    ImGuiLayer imguiLayer;
};
} // namespace editor
