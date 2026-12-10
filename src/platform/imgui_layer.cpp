#include "imgui_layer.h"
#include "host_platform.h"
#include "ui/editor_theme.h"
#include "graphics/render_pass.h"
#include "graphics/renderer.h"
#include "sdl/window/window_backend.h"
#include "utils/logger.h"
#include "window/window_manager.h"

#include "compiled/warning_off.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>
#include "compiled/warning_on.h"

namespace editor
{
Bool ImGuiLayer::Initialize(const std::function<void()> &on_close_requested)
{
    if (initialized)
    {
        return true;
    }
    onCloseRequested = on_close_requested;

    const auto &window = window::Manager::GetInstance()->GetWindow(0);
    const auto *sdl_backend = static_cast<const window::sdl::WindowBackend *>(window.backend);
    if (!sdl_backend || !sdl_backend->sdlWindow)
    {
        LOGERROR("Editor requires the SDL window backend");
        return false;
    }

    host::OnWindowCreated(sdl_backend->sdlWindow);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    io.IniFilename = host::GetLayoutIniPath();
    ApplyEditorTheme();

    if (!ImGui_ImplSDL3_InitForOpenGL(sdl_backend->sdlWindow, sdl_backend->renderContext))
    {
        LOGERROR("ImGui SDL3 backend initialization failed");
        return false;
    }
#ifdef __EMSCRIPTEN__
    const Bool opengl_initialized = ImGui_ImplOpenGL3_Init("#version 300 es");
#else
    const Bool opengl_initialized = ImGui_ImplOpenGL3_Init("#version 330");
#endif
    if (!opengl_initialized)
    {
        LOGERROR("ImGui OpenGL3 backend initialization failed");
        return false;
    }

    window::Manager::GetInstance()->AddWindowMessageListener(
        [this](const window::WindowMessage &message)
        {
            if (!initialized)
            {
                return;
            }
            const auto *event = static_cast<const SDL_Event *>(message.backendData);
            ImGui_ImplSDL3_ProcessEvent(event);
            if ((event->type == SDL_EVENT_QUIT || event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) &&
                onCloseRequested)
            {
                onCloseRequested();
            }
        }
    );

    graphics::Renderer::GetInstance()->AddRenderPass(graphics::RenderPass{
        "EditorImGuiRenderPass", nullptr, nullptr,
        [this](const graphics::RenderQueue &, const graphics::Camera &, const graphics::SceneInfo &)
        {
            if (!frameReady)
            {
                return;
            }
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            frameReady = false;
        }
    });

    initialized = true;
    return true;
}

Bool ImGuiLayer::IsInitialized() const
{
    return initialized;
}

void ImGuiLayer::BeginFrame()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::EndFrame()
{
    ImGui::Render();
    frameReady = true;
}

void ImGuiLayer::Shutdown()
{
    if (!initialized)
    {
        return;
    }
    initialized = false;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}
} // namespace editor
