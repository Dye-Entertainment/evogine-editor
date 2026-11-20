#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <functional>
#include "compiled/warning_on.h"

namespace editor
{
class ImGuiLayer final
{
  public:
    Bool Initialize(const std::function<void()> &on_close_requested);
    Bool IsInitialized() const;
    void BeginFrame();
    void EndFrame();
    void Shutdown();

  private:
    Bool initialized{false};
    Bool frameReady{false};
    std::function<void()> onCloseRequested;
};
} // namespace editor
