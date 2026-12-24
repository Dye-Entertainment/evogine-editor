#include "editor_ui.h"
#include "file_browser.h"
#include "panel_utils.h"
#include "viewport_panel.h"
#include "platform/host_platform.h"
#include "state/diagnostics.h"
#include "state/editor_state_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
const Char *TaskName(const Int32 kind)
{
    switch (kind)
    {
    case 0:
        return "Compile scripts";
    case 1:
        return "Build game";
    default:
        return "Play";
    }
}

std::string ReplaceAll(std::string text, const std::string &from, const std::string &to)
{
    for (size_t position = text.find(from); position != std::string::npos; position = text.find(from, position + to.size()))
    {
        text.replace(position, from.size(), to);
    }
    return text;
}

std::string ShellQuote(const std::string &text)
{
    return "'" + ReplaceAll(text, "'", "'\\''") + "'";
}

void PathField(const Char *label, std::filesystem::path &path, Bool &changed)
{
    std::string text = path.string();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText(label, &text))
    {
        path = text;
    }
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();
}
} // namespace

void EditorUi::DrawProjectMenuItems(EditorState &state)
{
    if (ImGui::MenuItem("Open Project..."))
    {
        ui.fileBrowserPurpose = FileBrowserPurpose::OPEN_PROJECT;
        const auto start = state.project ? state.project->root : host::GetWorkDirectory();
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Open Project", start, PROJECT_EXTENSION);
    }
    if (ImGui::BeginMenu("Recent Projects", !state.settings.recentProjects.empty()))
    {
        std::optional<std::filesystem::path> chosen;
        for (const auto &recent : state.settings.recentProjects)
        {
            if (ImGui::MenuItem(recent.string().c_str()))
            {
                chosen = recent;
            }
        }
        ImGui::EndMenu();
        if (chosen)
        {
            OpenProject(state, *chosen);
            ui.viewport.requestFrameAll = true;
            scriptsScannedAt = -1000.0;
        }
    }
    if (ImGui::MenuItem("Project Settings...", nullptr, false, state.project != nullptr))
    {
        ui.showProject = true;
    }
    if (ImGui::MenuItem("Close Project", nullptr, false, state.project != nullptr))
    {
        CloseProject(state);
    }
}

void EditorUi::DrawProjectWindow(EditorState &state)
{
    if (!ui.showProject || !state.project)
    {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(640.0f, 560.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Project Settings", &ui.showProject))
    {
        ImGui::End();
        return;
    }
    Project &project = *state.project;
    Bool changed = false;
    ImGui::TextDisabled("%s", project.path.string().c_str());
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##project_name", &project.name);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();

    ImGui::SeparatorText("Folders");
    ImGui::TextUnformatted("game:// mount (the game's resources)");
    PathField("##mount_game", project.mounts["game"], changed);
    ImGui::TextUnformatted("Scenes");
    PathField("##scenes", project.scenesFolder, changed);
    ImGui::TextUnformatted("Prefabs");
    PathField("##prefabs", project.prefabsFolder, changed);
    ImGui::TextUnformatted("Haxe sources");
    PathField("##scripts", project.scriptsFolder, changed);
    ImGui::TextUnformatted("Package of new systems");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##systems_package", &project.systemsPackage);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();
    ImGui::TextUnformatted("Start scene");
    PathField("##start_scene", project.startScene, changed);
    ImGui::TextUnformatted("Component template folders");
    for (size_t index = 0; index < project.templateFolders.size(); ++index)
    {
        ImGui::PushID(static_cast<Int32>(index));
        PathField("##template_folder", project.templateFolders[index], changed);
        ImGui::PopID();
    }

    ImGui::SeparatorText("Build");
    ImGui::TextUnformatted("Compile scripts (F7)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##compile_scripts", &project.compileScripts.command);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();
    PathField("##compile_scripts_folder", project.compileScripts.workingDirectory, changed);
    ImGui::TextUnformatted("Build game (F8)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##build_game", &project.buildGame.command);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();
    PathField("##build_game_folder", project.buildGame.workingDirectory, changed);
    Int32 before = static_cast<Int32>(project.buildBeforePlay);
    ImGui::TextUnformatted("Before Play, build");
    ImGui::SameLine();
    changed = ImGui::RadioButton("nothing", &before, 0) || changed;
    ImGui::SameLine();
    changed = ImGui::RadioButton("the scripts", &before, 1) || changed;
    ImGui::SameLine();
    changed = ImGui::RadioButton("the whole game", &before, 2) || changed;
    project.buildBeforePlay = static_cast<BuildBeforePlay>(before);
    ImGui::TextUnformatted("Code editor ({file} {line}; empty: VS Code if installed, else the desktop's default)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##code_editor", "e.g. code -g {file}:{line}", &project.codeEditor);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();

    ImGui::TextUnformatted("Camera view in scene units (drawn around cameras in the Scene view; 0 hides it)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    Float view[2] = {project.viewWidth, project.viewHeight};
    if (ImGui::DragFloat2("##camera_view", view, 1.0f, 0.0f, 100000.0f, "%.0f"))
    {
        project.viewWidth = view[0];
        project.viewHeight = view[1];
    }
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();

    DrawGameSettings(state);
    if (changed)
    {
        SaveOpenProject(state);
        ConfigureTemplateDirectories(state, state.engineTemplateDirectories);
        scriptsScannedAt = -1000.0;
    }
    ImGui::End();
}

void EditorUi::RefreshScriptClasses(EditorState &state, const Bool force)
{
    if (!state.project)
    {
        scriptClasses.clear();
        return;
    }
    if (!force && state.time - scriptsScannedAt < 2.0)
    {
        return;
    }
    scriptsScannedAt = state.time;
    scriptClasses = ScanScriptClasses(*state.project);
}

void EditorUi::DrawScriptsPanel(EditorState &state)
{
    if (!ui.showScripts)
    {
        return;
    }
    DockNextToIfNew("Scripts", "Hierarchy");
    if (!ImGui::Begin("Scripts", &ui.showScripts))
    {
        ImGui::End();
        return;
    }
    if (!state.project)
    {
        ImGui::TextWrapped("Open a project (File > Open Project...) to see its Haxe scripts here.");
        ImGui::End();
        return;
    }
    RefreshScriptClasses(state, false);
    ImGui::BeginDisabled(IsBuilding());
    if (ImGui::Button("Compile (F7)"))
    {
        QueueTask(state, ToolTaskKind::COMPILE_SCRIPTS);
    }
    ImGui::SameLine();
    if (ImGui::Button("Build Game (F8)"))
    {
        QueueTask(state, ToolTaskKind::BUILD_GAME);
    }
    ImGui::EndDisabled();
    if (IsBuilding())
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s...", runningTask ? TaskName(static_cast<Int32>(runningTask->kind)) : "Building");
        ImGui::SameLine();
        if (ImGui::SmallButton("Cancel"))
        {
            CancelTasks(state);
        }
    }

    ImGui::SetNextItemWidth(-90.0f);
    const Bool create = ImGui::InputTextWithHint("##new_script", "NewSystem", &ui.newScriptName, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("New System") || create) && !ui.newScriptName.empty())
    {
        std::string error;
        if (const auto path = CreateSystemScript(*state.project, ui.newScriptName, error))
        {
            EDITOR_LOG(state, LogLevel::INFO, "Created " + path->string(), *path, 1);
            OpenInCodeEditor(state, *path, 1);
            ui.newScriptName.clear();
            RefreshScriptClasses(state, true);
        }
        else
        {
            EDITOR_LOG(state, LogLevel::ERROR, "New system: " + error);
        }
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##scripts_filter", "Filter...", &ui.scriptsFilter);
    ImGui::Separator();

    const auto &systems = state.scene.systems;
    if (ImGui::BeginTable("##scripts", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Class", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        for (const auto &script : scriptClasses)
        {
            if (!ui.scriptsFilter.empty() && !ContainsCaseInsensitive(script.name, ui.scriptsFilter))
            {
                continue;
            }
            ImGui::PushID(script.name.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const Bool in_scene = std::find(systems.begin(), systems.end(), script.name) != systems.end();
            if (script.isSystem)
            {
                ImGui::TextColored(in_scene ? ImVec4(0.55f, 0.85f, 0.55f, 1.0f) : ImVec4(0.85f, 0.85f, 0.9f, 1.0f), "%s", script.name.c_str());
            }
            else
            {
                ImGui::TextDisabled("%s", script.name.c_str());
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s:%d\n%s\nDouble-click to open", script.file.string().c_str(), script.line,
                                  script.isSystem ? (in_scene ? "A system this scene runs" : "A system (Add puts it in this scene)") : "A class");
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    OpenInCodeEditor(state, script.file, script.line);
                }
            }
            ImGui::TableSetColumnIndex(1);
            if (script.isSystem && !in_scene && ImGui::SmallButton("Add"))
            {
                RecordUndo(state, "Add system " + script.name);
                state.scene.systems.push_back(script.name);
                MarkDirty(state);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

Bool EditorUi::IsBuilding() const
{
    return tool.IsRunning() || runningTask.has_value() || !tasks.empty();
}

void EditorUi::CancelTasks(EditorState &state)
{
    tasks.clear();
    if (tool.IsRunning())
    {
        tool.Stop();
    }
    runningTask.reset();
    EDITOR_LOG(state, LogLevel::WARNING, "Build cancelled");
}

void EditorUi::RequestPlay(EditorState &state, const PlayValues &values)
{
    if (game.IsRunning())
    {
        EDITOR_LOG(state, LogLevel::WARNING, "The game is already running");
        return;
    }
    if (IsBuilding())
    {
        EDITOR_LOG(state, LogLevel::WARNING, "A build is running; Play when it is done");
        return;
    }
    if (GetGameLaunchSettings(state).saveBeforePlay && state.isDirty && !state.scenePath.empty())
    {
        SaveScene(state, state.scenePath);
    }
    if (state.project)
    {
        if (state.project->buildBeforePlay == BuildBeforePlay::GAME && !state.project->buildGame.command.empty())
        {
            QueueTask(state, ToolTaskKind::BUILD_GAME);
        }
        else if (state.project->buildBeforePlay == BuildBeforePlay::SCRIPTS && !state.project->compileScripts.command.empty())
        {
            QueueTask(state, ToolTaskKind::COMPILE_SCRIPTS);
        }
    }
    QueueTask(state, ToolTaskKind::PLAY, values);
}

void EditorUi::QueueTask(EditorState &state, const ToolTaskKind kind, const PlayValues &values)
{
    if (kind != ToolTaskKind::PLAY && !state.project)
    {
        EDITOR_LOG(state, LogLevel::WARNING, "Building needs an open project (File > Open Project...)");
        return;
    }
    tasks.push_back({kind, values});
    ui.showLog = true;
}

void EditorUi::PollTasks(EditorState &state)
{
    if (runningTask)
    {
        const auto handle_line = [&](const std::string &line)
        {
            const Diagnostic diagnostic = ParseDiagnostic(line, runningTaskDirectory);
            if (diagnostic.level == LogLevel::ERROR)
            {
                ++runningTaskErrors;
            }
            EDITOR_LOG(state, diagnostic.level, diagnostic.message, diagnostic.file, diagnostic.line);
        };
        tool.Poll(handle_line);
        if (tool.IsRunning())
        {
            return;
        }
        const Int32 code = tool.GetExitCode().value_or(-1);
        const std::string name = TaskName(static_cast<Int32>(runningTask->kind));
        const Double seconds = state.time - runningTaskStart;
        runningTask.reset();
        if (code != 0)
        {
            EDITOR_LOG(state, LogLevel::ERROR, name + " failed (exit code " + std::to_string(code) + ", " + std::to_string(runningTaskErrors) + " errors)");
            if (!tasks.empty())
            {
                EDITOR_LOG(state, LogLevel::WARNING, "Skipped what was queued after it");
            }
            tasks.clear();
            return;
        }
        char duration[32];
        std::snprintf(duration, sizeof(duration), "%.1f", seconds);
        EDITOR_LOG(state, LogLevel::INFO, name + " succeeded in " + duration + " s");
        if (runningTaskErrors == 0)
        {
            RefreshScriptClasses(state, true);
        }
    }
    if (tasks.empty())
    {
        return;
    }
    ToolTask task = std::move(tasks.front());
    tasks.pop_front();
    if (task.kind == ToolTaskKind::PLAY)
    {
        StartGame(state, task.values);
        return;
    }
    const ProjectCommand &command = task.kind == ToolTaskKind::COMPILE_SCRIPTS ? state.project->compileScripts : state.project->buildGame;
    if (command.command.empty())
    {
        EDITOR_LOG(state, LogLevel::WARNING, std::string(TaskName(static_cast<Int32>(task.kind))) + ": the project sets no command (Project Settings)");
        return;
    }
    runningTaskDirectory = command.workingDirectory.empty() ? state.project->root : command.workingDirectory;
    std::string error;
    EDITOR_LOG(state, LogLevel::INFO, std::string(TaskName(static_cast<Int32>(task.kind))) + ": " + command.command);
    if (!tool.Start("/bin/sh", {"-c", command.command + " 2>&1"}, runningTaskDirectory, {}, error))
    {
        EDITOR_LOG(state, LogLevel::ERROR, std::string(TaskName(static_cast<Int32>(task.kind))) + ": " + error);
        tasks.clear();
        return;
    }
    runningTask = task;
    runningTaskStart = state.time;
    runningTaskErrors = 0;
}

void EditorUi::OpenInCodeEditor(EditorState &state, const std::filesystem::path &file, const Int32 line)
{
    if constexpr (!GameProcess::IsSupported())
    {
        return;
    }
    std::string command = state.project ? state.project->codeEditor : std::string{};
    const std::string quoted_file = ShellQuote(file.string());
    const std::string line_text = std::to_string(std::max(line, 1));
    if (command.empty())
    {
        command = "if command -v code >/dev/null 2>&1; then code -g " + ShellQuote(file.string() + ":" + line_text) +
                  "; else xdg-open " + quoted_file + "; fi";
    }
    else
    {
        command = ReplaceAll(ReplaceAll(command, "{file}", quoted_file), "{line}", line_text);
    }
    if (opener.IsRunning())
    {
        opener.Poll([](const std::string &) {});
    }
    std::string error;
    if (!opener.Start("/bin/sh", {"-c", "(" + command + ") >/dev/null 2>&1 &"}, file.parent_path(), {}, error))
    {
        EDITOR_LOG(state, LogLevel::WARNING, "Cannot open " + file.string() + ": " + error);
        return;
    }
    EDITOR_LOG(state, LogLevel::INFO, "Opened " + file.filename().string() + ":" + line_text + " in the code editor");
}
} // namespace editor
