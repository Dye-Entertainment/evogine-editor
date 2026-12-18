#include "editor_application.h"
#include "core/command_line.h"
#include "core/scene.h"
#include "core/scene_manager.h"
#include "platform/host_platform.h"
#include "state/editor_state_utils.h"
#include "utils/logger.h"

#include "compiled/warning_off.h"
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <chrono>
#include <sstream>
#include <string>
#include "compiled/warning_on.h"

namespace
{
std::string templateDirectoriesOption;
std::string sceneOption;
std::string projectOption;
std::string settingsOption = editor::host::GetDefaultSettingsPath().string();

COMMAND_LINE_OPTION("-templates", templateDirectoriesOption);
COMMAND_LINE_OPTION("-scene", sceneOption);
COMMAND_LINE_OPTION("-project", projectOption);
COMMAND_LINE_OPTION("-settings", settingsOption);

std::vector<std::filesystem::path> SplitPaths(const std::string &text, const Char separator)
{
    std::vector<std::filesystem::path> paths;
    std::stringstream stream(text);
    std::string item;
    while (std::getline(stream, item, separator))
    {
        if (!item.empty())
        {
            paths.emplace_back(item);
        }
    }
    return paths;
}

class EditorHostScene final : public core::Scene
{
  public:
    explicit EditorHostScene(editor::EditorApplication *application) : application{application}
    {
    }

    void Update(const double elapsed_seconds) override
    {
        application->Tick(elapsed_seconds);
    }

    void Render() override
    {
    }

  private:
    editor::EditorApplication *application = nullptr;
};
} // namespace

namespace editor
{
Bool EditorApplication::DerrivedInitialize()
{
    state = std::make_unique<EditorState>();
    LoadSettings(*state, settingsOption);

    std::vector<std::filesystem::path> engine_directories = SplitPaths(EDITOR_ENGINE_TEMPLATE_DIRS, '|');
    for (const auto &directory : SplitPaths(templateDirectoriesOption, ';'))
    {
        const auto absolute = std::filesystem::absolute(directory);
        const Bool known = std::find(state->settings.projectTemplateDirectories.begin(), state->settings.projectTemplateDirectories.end(), absolute) !=
                           state->settings.projectTemplateDirectories.end();
        if (!known)
        {
            state->settings.projectTemplateDirectories.push_back(absolute);
        }
    }
    ConfigureTemplateDirectories(*state, engine_directories);
    ReloadTemplates(*state);

    if (!projectOption.empty())
    {
        OpenProject(*state, std::filesystem::absolute(projectOption));
    }
    if (!sceneOption.empty())
    {
        OpenScene(*state, sceneOption);
    }

    core::SceneManager::GetInstance()->AddScene("Editor", new EditorHostScene(this));
    return true;
}

void EditorApplication::Tick(const Double elapsed_seconds)
{
    if (!imguiLayer.IsInitialized())
    {
        if (!imguiLayer.Initialize([this]() { ui.RequestQuit(*state); }))
        {
            LOGERROR("Failed to initialize the editor UI");
            Quit();
            return;
        }
    }
    static const auto start_time = std::chrono::steady_clock::now();
    state->time = std::chrono::duration<Double>(std::chrono::steady_clock::now() - start_time).count();
    PollTemplateChanges(*state);

    imguiLayer.BeginFrame();
    ui.Draw(*state);
    imguiLayer.EndFrame();
    (void)elapsed_seconds;
}

Bool EditorApplication::UpdateLoop(const Double elapsed_seconds)
{
    SDL_Delay(1);
    (void)elapsed_seconds;
    return true;
}

void EditorApplication::Destroy()
{
    if (state)
    {
        SaveSettings(*state);
    }
    imguiLayer.Shutdown();
    GameApplication::Destroy();
}
} // namespace editor
