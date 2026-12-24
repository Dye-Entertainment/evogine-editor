#include "editor_ui.h"
#include "hierarchy_panel.h"
#include "inspector_panel.h"
#include "panel_utils.h"
#include "template_panel.h"
#include "viewport_3d.h"
#include "viewport_panel.h"
#include "core/application.h"
#include "asset_utils.h"
#include "platform/host_platform.h"
#include "scene/editor_scene_utils.h"
#include "state/diagnostics.h"
#include "state/editor_state_utils.h"
#include "state/source_map.h"

#include "compiled/warning_off.h"
#include <imgui.h>
#include <regex>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr const Char *SCENE_EXTENSION = ".scene.json";

std::filesystem::path GetBrowseStart(const EditorState &state)
{
    if (!state.scenePath.empty())
    {
        return state.scenePath;
    }
    if (!state.settings.recentScenes.empty())
    {
        return state.settings.recentScenes.front().parent_path();
    }
    return host::GetWorkDirectory();
}

// Script errors point into the generated JavaScript ("at added (game://scripts/game.js:2280:3)").
// With a source map next to the script, the Log entry points at the Haxe line it came from.
void MapScriptPosition(const EditorState &state, Diagnostic &diagnostic)
{
    if (!diagnostic.file.empty())
    {
        return;
    }
    static const std::regex POSITION(R"(([A-Za-z]+://[^\s:()]+\.js|/[^\s:()]+\.js):(\d+):(\d+))");
    std::smatch match;
    if (!std::regex_search(diagnostic.message, match, POSITION))
    {
        return;
    }
    const auto script = ResolveScenePath(state, match[1].str());
    if (const auto location = MapScriptLocation(script, std::stoi(match[2].str()), std::stoi(match[3].str())))
    {
        diagnostic.file = location->file;
        diagnostic.line = location->line;
        diagnostic.message += "  -> " + location->file.filename().string() + ":" + std::to_string(location->line);
    }
}
} // namespace

void EditorUi::Draw(EditorState &state)
{
    DrawDockSpace();
    DrawMenuBar(state);
    DrawStatusBar(state);
    HandleShortcuts(state);
    PollGame(state);
    PollTasks(state);
    if (opener.IsRunning())
    {
        opener.Poll([](const std::string &) {});
    }
    ui.gameRunning = game.IsRunning();
    ui.gameConfigured = !GetGameLaunchSettings(state).executable.empty();
    if constexpr (host::IsWeb())
    {
        PollLocalFolder(state);
    }

    DrawHierarchyPanel(state, ui);
    DrawViewportPanel(state, ui);
    DrawInspectorPanel(state, ui);
    DrawTemplatePanel(state, ui);
    DrawScriptsPanel(state);
    DrawLogPanel(state);
    DrawAssetsPanel(state);
    DrawSettingsWindow(state);
    DrawProjectWindow(state);
    DrawShortcutsWindow();
    if (ui.playRequest)
    {
        const PlayValues values = std::move(*ui.playRequest);
        ui.playRequest.reset();
        RequestPlay(state, values);
    }
    if (ui.showDemo)
    {
        ImGui::ShowDemoWindow(&ui.showDemo);
    }

    if (state.quitRequested)
    {
        state.quitRequested = false;
        RunOrConfirm(state, PendingAction::QUIT);
    }
    DrawUnsavedChangesPopup(state);
    DrawFileBrowser(state);

    if (state.history.pendingEdit && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        EndContinuousEdit(state, true);
    }
}

void EditorUi::RequestQuit(EditorState &state)
{
    state.quitRequested = true;
}

void EditorUi::DrawDockSpace()
{
    const ImGuiID dockspace_id = ImGui::GetID("EditorDockSpace");
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    if (!ui.layoutInitialized)
    {
        ui.layoutInitialized = true;
        if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
        {
            ImGui::DockBuilderRemoveNode(dockspace_id);
            ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);
            ImGuiID center = dockspace_id;
            const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
            const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30f, nullptr, &center);
            const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.36f, nullptr, &center);
            ImGui::DockBuilderDockWindow("Hierarchy", left);
            ImGui::DockBuilderDockWindow("Scripts", left);
            ImGui::DockBuilderDockWindow("Inspector", right);
            ImGui::DockBuilderDockWindow("Scene", center);
            ImGui::DockBuilderDockWindow("Component Templates", bottom);
            ImGui::DockBuilderDockWindow("Log", bottom);
            ImGui::DockBuilderDockWindow("Assets", bottom);
            ImGui::DockBuilderFinish(dockspace_id);
        }
    }
    ImGui::DockSpaceOverViewport(dockspace_id, viewport);
}

void EditorUi::DrawMenuBar(EditorState &state)
{
    if (!ImGui::BeginMainMenuBar())
    {
        return;
    }
    if (ImGui::BeginMenu("File"))
    {
        if (ImGui::MenuItem("New Scene", "Ctrl+N"))
        {
            RunOrConfirm(state, PendingAction::NEW_SCENE);
        }
        if (ImGui::MenuItem("Open Scene...", "Ctrl+O"))
        {
            BeginOpenScene(state);
        }
        if (ImGui::BeginMenu("Open Recent", !state.settings.recentScenes.empty()))
        {
            for (const auto &recent : state.settings.recentScenes)
            {
                if (ImGui::MenuItem(recent.string().c_str()))
                {
                    ui.pendingOpenPath = recent;
                    RunOrConfirm(state, PendingAction::OPEN_SCENE);
                }
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        ImGui::Separator();
        DrawProjectMenuItems(state);
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S"))
        {
            SaveCurrentScene(state);
        }
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S"))
        {
            BeginSaveSceneAs(state);
        }
        if constexpr (host::IsWeb())
        {
            DrawBrowserFileMenuItems(state);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Settings..."))
        {
            ui.showSettings = true;
        }
        if constexpr (!host::IsWeb())
        {
            ImGui::Separator();
            if (ImGui::MenuItem("Exit"))
            {
                RequestQuit(state);
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit"))
    {
        const std::string undo_label = state.history.undoStack.empty() ? "Undo" : "Undo " + state.history.undoStack.back().label;
        const std::string redo_label = state.history.redoStack.empty() ? "Redo" : "Redo " + state.history.redoStack.back().label;
        if (ImGui::MenuItem(undo_label.c_str(), "Ctrl+Z", false, !state.history.undoStack.empty()))
        {
            Undo(state);
        }
        if (ImGui::MenuItem(redo_label.c_str(), "Ctrl+Y", false, !state.history.redoStack.empty()))
        {
            Redo(state);
        }
        ImGui::Separator();
        const Bool has_selection = FindEntity(state.scene, state.selection) != nullptr;
        if (ImGui::MenuItem("Duplicate Entity", "Ctrl+D", false, has_selection))
        {
            DuplicateSelectedEntity(state);
        }
        if (ImGui::MenuItem("Delete Entity", "Del", false, has_selection))
        {
            DeleteSelectedEntity(state);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Entity"))
    {
        if (ImGui::MenuItem("Create Entity", "Ctrl+Shift+N"))
        {
            Select(state, CreateEntityWithDefaults(state, NO_ENTITY));
            BeginRename(state, ui, state.selection);
        }
        if (ImGui::MenuItem("Create Child", nullptr, false, FindEntity(state.scene, state.selection) != nullptr))
        {
            Select(state, CreateEntityWithDefaults(state, state.selection));
            BeginRename(state, ui, state.selection);
        }
        ImGui::Separator();
        DrawCreate3DMenuItems(state, ui);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Templates"))
    {
        if (ImGui::MenuItem("Reload Templates", "F5"))
        {
            ReloadTemplates(state);
        }
        if (ImGui::MenuItem("Auto-reload on file change", nullptr, &state.autoReloadTemplates))
        {
            SaveSettings(state);
        }
        if (ImGui::MenuItem("Template Folders..."))
        {
            ui.showSettings = true;
        }
        ImGui::EndMenu();
    }
    DrawGameMenu(state);
    if (ImGui::BeginMenu("View"))
    {
        ImGui::MenuItem("Hierarchy", nullptr, &ui.showHierarchy);
        ImGui::MenuItem("Scene", nullptr, &ui.showViewport);
        ImGui::MenuItem("Inspector", nullptr, &ui.showInspector);
        ImGui::MenuItem("Component Templates", nullptr, &ui.showTemplates);
        ImGui::MenuItem("Log", nullptr, &ui.showLog);
        ImGui::MenuItem("Scripts", nullptr, &ui.showScripts);
        ImGui::MenuItem("Assets", nullptr, &ui.showAssets);
        ImGui::MenuItem("Project Settings", nullptr, &ui.showProject, state.project != nullptr);
        ImGui::Separator();
        ImGui::MenuItem("ImGui Demo", nullptr, &ui.showDemo);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help"))
    {
        ImGui::MenuItem("Keyboard Shortcuts", nullptr, &ui.showShortcuts);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void EditorUi::DrawStatusBar(EditorState &state)
{
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
    if (ImGui::BeginViewportSideBar("##status_bar", ImGui::GetMainViewport(), ImGuiDir_Down, ImGui::GetFrameHeight(), flags))
    {
        if (ImGui::BeginMenuBar())
        {
            ImGui::TextUnformatted(GetSceneDisplayName(state).c_str());
            ImGui::Separator();
            ImGui::Text("%zu entities", state.scene.entities.size());
            ImGui::Separator();
            ImGui::Text("%zu templates", state.registry.GetTemplates().size());
            if (state.project)
            {
                ImGui::Separator();
                ImGui::TextUnformatted(state.project->name.c_str());
            }
            if (IsBuilding())
            {
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Building...");
            }
            if (game.IsRunning())
            {
                ImGui::Separator();
                if (game.IsPaused())
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Game paused");
                }
                else
                {
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1.0f), "Game running");
                }
            }
            if (!state.registry.GetLoadErrors().empty())
            {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "(%zu failed)", state.registry.GetLoadErrors().size());
            }
            if (!state.log.empty())
            {
                ImGui::Separator();
                const auto &last = state.log.back();
                const ImVec4 color = last.level == LogLevel::ERROR ? ImVec4(1.0f, 0.45f, 0.4f, 1.0f)
                                     : last.level == LogLevel::WARNING ? ImVec4(1.0f, 0.75f, 0.3f, 1.0f)
                                                                       : ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
                ImGui::TextColored(color, "%s", last.message.c_str());
            }
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
}

void EditorUi::DrawLogPanel(EditorState &state)
{
    if (!ui.showLog)
    {
        return;
    }
    if (!ImGui::Begin("Log", &ui.showLog))
    {
        ImGui::End();
        return;
    }
    if (ImGui::Button("Clear"))
    {
        state.log.clear();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Info", &ui.logShowInfo);
    ImGui::SameLine();
    ImGui::Checkbox("Warnings", &ui.logShowWarnings);
    ImGui::SameLine();
    ImGui::Checkbox("Errors", &ui.logShowErrors);
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &ui.logAutoScroll);
    ImGui::Separator();
    if (ImGui::BeginChild("##log_lines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        for (const auto &entry : state.log)
        {
            if ((entry.level == LogLevel::INFO && !ui.logShowInfo) || (entry.level == LogLevel::WARNING && !ui.logShowWarnings) ||
                (entry.level == LogLevel::ERROR && !ui.logShowErrors))
            {
                continue;
            }
            const ImVec4 color = entry.level == LogLevel::ERROR ? ImVec4(1.0f, 0.45f, 0.4f, 1.0f)
                                 : entry.level == LogLevel::WARNING ? ImVec4(1.0f, 0.75f, 0.3f, 1.0f)
                                                                    : ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
            ImGui::TextDisabled("%7.1fs", entry.timestamp);
            ImGui::SameLine();
            ImGui::TextColored(color, "%s", entry.message.c_str());
            if (!entry.file.empty() && ImGui::IsItemHovered())
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s:%d\nDouble-click to open", entry.file.string().c_str(), entry.line);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    OpenInCodeEditor(state, entry.file, entry.line);
                }
            }
        }
        if (ui.logAutoScroll && state.log.size() != ui.lastSeenLogSize)
        {
            ImGui::SetScrollHereY(1.0f);
        }
        ui.lastSeenLogSize = state.log.size();
    }
    ImGui::EndChild();
    ImGui::End();
}

void EditorUi::DrawSettingsWindow(EditorState &state)
{
    if (!ui.showSettings)
    {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(720.0f, 420.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Settings", &ui.showSettings))
    {
        ImGui::End();
        return;
    }
    ImGui::SeparatorText("Component template folders");
    ImGui::TextWrapped("Templates are read at runtime from these folders; nothing is compiled. When two folders define the same component name, the later folder wins (project folders come after engine folders).");

    std::optional<std::filesystem::path> to_remove;
    if (ImGui::BeginTable("##folders", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();
        for (const auto &directory : state.registry.GetDirectories())
        {
            ImGui::PushID(directory.path.string().c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            std::error_code error_code;
            if (std::filesystem::is_directory(directory.path, error_code))
            {
                ImGui::TextUnformatted(directory.path.string().c_str());
            }
            else
            {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s (missing)", directory.path.string().c_str());
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(GetTemplateDirectoryLabel(directory).c_str());
            ImGui::TableSetColumnIndex(2);
            if (!directory.isEngine && ImGui::SmallButton("Remove"))
            {
                to_remove = directory.path;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (to_remove)
    {
        auto &directories = state.settings.projectTemplateDirectories;
        directories.erase(std::remove_if(directories.begin(), directories.end(),
                                         [&](const std::filesystem::path &path)
                                         {
                                             std::error_code error_code;
                                             return path == *to_remove || std::filesystem::weakly_canonical(path, error_code) == *to_remove;
                                         }),
                          directories.end());
        state.registry.RemoveDirectory(*to_remove);
        SaveSettings(state);
        ReloadTemplates(state);
    }
    if (ImGui::Button("Add Folder..."))
    {
        ui.fileBrowserPurpose = FileBrowserPurpose::ADD_TEMPLATE_FOLDER;
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::SELECT_FOLDER, "Add Template Folder", host::GetWorkDirectory(), "");
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Auto-reload templates on file change", &state.autoReloadTemplates))
    {
        SaveSettings(state);
    }

    ImGui::SeparatorText("New templates");
    const std::string current = GetDefaultNewTemplateDirectory(state).string();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##new_template_folder", current.c_str()))
    {
        for (const auto &directory : state.registry.GetDirectories())
        {
            if (ImGui::Selectable(directory.path.string().c_str(), directory.path.string() == current))
            {
                state.settings.newTemplateDirectory = directory.path;
                SaveSettings(state);
            }
        }
        ImGui::EndCombo();
    }
    DrawGameSettings(state);
    ImGui::TextDisabled("Settings file: %s", state.settings.settingsPath.string().c_str());
    ImGui::End();
}

void EditorUi::DrawShortcutsWindow()
{
    if (!ui.showShortcuts)
    {
        return;
    }
    if (!ImGui::Begin("Keyboard Shortcuts", &ui.showShortcuts, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::End();
        return;
    }
    const std::pair<const Char *, const Char *> shortcuts[] = {
        {"Ctrl+N", "New scene"},
        {"Ctrl+O", "Open scene"},
        {"Ctrl+S / Ctrl+Shift+S", "Save / Save as"},
        {"Ctrl+Z / Ctrl+Y", "Undo / Redo"},
        {"Ctrl+Shift+N", "Create entity"},
        {"Ctrl+click", "Add to / remove from the selection (Hierarchy, Scene)"},
        {"Ctrl+D", "Duplicate selected entities"},
        {"Delete", "Delete selected entities"},
        {"F2", "Rename selected entity"},
        {"F5", "Reload component templates"},
        {"Ctrl+P", "Play / stop the game"},
        {"Ctrl+Shift+P", "Pause / resume the running game"},
        {"Scene: right click", "Play from here"},
        {"Scene: F / Home", "Frame selected / all"},
        {"Scene: Ctrl+drag", "Snap to grid while moving"},
    };
    if (ImGui::BeginTable("##shortcuts", 2, ImGuiTableFlags_RowBg))
    {
        for (const auto &[keys, description] : shortcuts)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(keys);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(description);
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void EditorUi::HandleShortcuts(EditorState &state)
{
    const ImGuiIO &io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
    {
        return;
    }
    const Bool ctrl = io.KeyCtrl;
    const Bool shift = io.KeyShift;
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_N, false))
    {
        RunOrConfirm(state, PendingAction::NEW_SCENE);
    }
    else if (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_N, false))
    {
        Select(state, CreateEntityWithDefaults(state, NO_ENTITY));
        BeginRename(state, ui, state.selection);
    }
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_O, false))
    {
        BeginOpenScene(state);
    }
    else if (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        BeginSaveSceneAs(state);
    }
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        SaveCurrentScene(state);
    }
    else if ((ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_Z)))
    {
        Undo(state);
    }
    else if ((ctrl && ImGui::IsKeyPressed(ImGuiKey_Y)) || (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_Z)))
    {
        Redo(state);
    }
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false))
    {
        DuplicateSelectedEntity(state);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    {
        DeleteSelectedEntity(state);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_F2, false))
    {
        ui.showHierarchy = true;
        BeginRename(state, ui, state.selection);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_F5, false))
    {
        ReloadTemplates(state);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_F7, false) && state.project && !IsBuilding())
    {
        QueueTask(state, ToolTaskKind::COMPILE_SCRIPTS);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_F8, false) && state.project && !IsBuilding())
    {
        QueueTask(state, ToolTaskKind::BUILD_GAME);
    }
    else if (ctrl && ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_P, false) && game.IsRunning())
    {
        game.SetPaused(!game.IsPaused());
        EDITOR_LOG(state, LogLevel::INFO, game.IsPaused() ? "Paused the game" : "Resumed the game");
    }
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_P, false) && GameProcess::IsSupported())
    {
        if (game.IsRunning())
        {
            ui.gameStopRequested = true;
            game.Stop();
        }
        else
        {
            ui.playRequest = GetPlayValues(state, std::nullopt);
        }
    }
}

void EditorUi::RunOrConfirm(EditorState &state, const PendingAction action)
{
    ui.pendingAction = action;
    if (state.isDirty)
    {
        ui.requestUnsavedPopup = true;
        return;
    }
    ExecutePendingAction(state);
}

void EditorUi::ExecutePendingAction(EditorState &state)
{
    const PendingAction action = ui.pendingAction;
    ui.pendingAction = PendingAction::NONE;
    switch (action)
    {
    case PendingAction::NEW_SCENE:
        NewScene(state);
        ui.viewport.requestFrameAll = true;
        break;
    case PendingAction::OPEN_SCENE:
        if (OpenScene(state, ui.pendingOpenPath))
        {
            ui.viewport.requestFrameAll = true;
        }
        break;
    case PendingAction::QUIT:
        state.quitConfirmed = true;
        SaveSettings(state);
        core::Application::GetInstance()->Quit();
        break;
    case PendingAction::NONE:
        break;
    }
}

void EditorUi::DrawUnsavedChangesPopup(EditorState &state)
{
    if (ui.requestUnsavedPopup)
    {
        ui.requestUnsavedPopup = false;
        ImGui::OpenPopup("Unsaved Changes");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Unsaved Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return;
    }
    ImGui::Text("Save changes to %s?", state.scenePath.empty() ? "Untitled" : state.scenePath.filename().string().c_str());
    ImGui::Spacing();
    if (ImGui::Button("Save", ImVec2(110.0f, 0.0f)))
    {
        ImGui::CloseCurrentPopup();
        if (state.scenePath.empty())
        {
            BeginSaveSceneAs(state);
        }
        else if (SaveCurrentScene(state))
        {
            ExecutePendingAction(state);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(110.0f, 0.0f)))
    {
        ImGui::CloseCurrentPopup();
        state.isDirty = false;
        ExecutePendingAction(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        ui.pendingAction = PendingAction::NONE;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorUi::DrawFileBrowser(EditorState &state)
{
    const auto chosen = editor::DrawFileBrowser(ui.fileBrowser);
    if (!chosen)
    {
        if (!ImGui::IsPopupOpen("###FileBrowser") && !ui.fileBrowser.requestOpen && ui.fileBrowserPurpose == FileBrowserPurpose::SAVE_SCENE &&
            ui.pendingAction != PendingAction::NONE && !ImGui::IsPopupOpen("Unsaved Changes"))
        {
            ui.pendingAction = PendingAction::NONE;
            ui.fileBrowserPurpose = FileBrowserPurpose::NONE;
        }
        return;
    }
    const FileBrowserPurpose purpose = ui.fileBrowserPurpose;
    ui.fileBrowserPurpose = FileBrowserPurpose::NONE;
    switch (purpose)
    {
    case FileBrowserPurpose::OPEN_SCENE:
        ui.pendingOpenPath = *chosen;
        RunOrConfirm(state, PendingAction::OPEN_SCENE);
        break;
    case FileBrowserPurpose::SAVE_SCENE:
        if (SaveScene(state, *chosen) && ui.pendingAction != PendingAction::NONE)
        {
            ExecutePendingAction(state);
        }
        break;
    case FileBrowserPurpose::ADD_TEMPLATE_FOLDER:
        if (state.registry.AddDirectory(*chosen, false))
        {
            state.settings.projectTemplateDirectories.push_back(*chosen);
            SaveSettings(state);
            ReloadTemplates(state);
        }
        break;
    case FileBrowserPurpose::UPLOAD_FILES:
        host::UploadFiles(*chosen);
        break;
    case FileBrowserPurpose::CHOOSE_GAME_EXECUTABLE:
        GetGameLaunchSettings(state).executable = *chosen;
        SaveOpenProject(state);
        SaveSettings(state);
        break;
    case FileBrowserPurpose::DOWNLOAD_FILE:
        host::DownloadFile(*chosen);
        break;
    case FileBrowserPurpose::OPEN_PROJECT:
        if (OpenProject(state, *chosen))
        {
            ui.viewport.requestFrameAll = true;
            scriptsScannedAt = -1000.0;
        }
        break;
    case FileBrowserPurpose::NEW_PROJECT_FOLDER:
        ui.newProjectFolder = *chosen;
        ui.requestNewProjectPopup = true;
        break;
    case FileBrowserPurpose::IMPORT_ASSET:
        ui.lastImportSource = chosen->parent_path();
        if (const auto imported = ImportAsset(state, *chosen, ui.importTarget))
        {
            ui.selectedAsset = *imported;
        }
        break;
    case FileBrowserPurpose::NONE:
        break;
    }
}

void EditorUi::DrawBrowserFileMenuItems(EditorState &state)
{
    ImGui::Separator();
    if (ImGui::MenuItem("Open Local Folder..."))
    {
        host::OpenLocalFolder();
    }
    if (const std::string folder = host::GetReopenableLocalFolderName(); !folder.empty())
    {
        if (ImGui::MenuItem(("Reopen Local Folder '" + folder + "'").c_str()))
        {
            host::ReopenLocalFolder();
        }
    }
    if (ImGui::MenuItem("Download Scene", nullptr, false, !state.scenePath.empty()))
    {
        if (SaveCurrentScene(state))
        {
            host::DownloadFile(state.scenePath);
        }
    }
    if (ImGui::MenuItem("Download File..."))
    {
        ui.fileBrowserPurpose = FileBrowserPurpose::DOWNLOAD_FILE;
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Download File", GetBrowseStart(state), "");
    }
    if (ImGui::MenuItem("Upload Files..."))
    {
        ui.fileBrowserPurpose = FileBrowserPurpose::UPLOAD_FILES;
        const std::filesystem::path start = state.scenePath.empty() ? host::GetWorkDirectory() : state.scenePath.parent_path();
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::SELECT_FOLDER, "Upload Into Folder", start, "");
    }
}

// A local folder finished loading: report it and let the user pick a scene inside it
void EditorUi::PollLocalFolder(EditorState &state)
{
    const auto folder = host::TakeOpenedLocalFolder();
    if (!folder)
    {
        return;
    }
    std::string message = "Opened local folder " + folder->path.filename().string();
    message += folder->connected ? " (saves go straight to the files on disk)" : " (a copy: download changed files to keep them)";
    EDITOR_LOG(state, LogLevel::INFO, message);
    if (folder->skippedFiles > 0)
    {
        EDITOR_LOG(state, LogLevel::WARNING, std::to_string(folder->skippedFiles) + " files in the folder were too large or too many to load");
    }
    ui.fileBrowserPurpose = FileBrowserPurpose::OPEN_SCENE;
    OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Open Scene", folder->path, SCENE_EXTENSION);
}

void EditorUi::BeginOpenScene(EditorState &state)
{
    ui.fileBrowserPurpose = FileBrowserPurpose::OPEN_SCENE;
    OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Open Scene", GetBrowseStart(state), SCENE_EXTENSION);
}

void EditorUi::BeginSaveSceneAs(EditorState &state)
{
    ui.fileBrowserPurpose = FileBrowserPurpose::SAVE_SCENE;
    const std::filesystem::path start = state.scenePath.empty() ? GetBrowseStart(state) / ("untitled" + std::string(SCENE_EXTENSION)) : state.scenePath;
    OpenFileBrowser(ui.fileBrowser, FileBrowserMode::SAVE_FILE, "Save Scene As", start, SCENE_EXTENSION);
}

Bool EditorUi::SaveCurrentScene(EditorState &state)
{
    if (state.scenePath.empty())
    {
        BeginSaveSceneAs(state);
        return false;
    }
    return SaveScene(state, state.scenePath);
}

void EditorUi::DrawGameMenu(EditorState &state)
{
    if (!ImGui::BeginMenu("Game"))
    {
        return;
    }
    const Bool supported = GameProcess::IsSupported();
    const Bool configured = !GetGameLaunchSettings(state).executable.empty();
    if (ImGui::MenuItem("Compile Scripts", "F7", false, state.project && !IsBuilding()))
    {
        QueueTask(state, ToolTaskKind::COMPILE_SCRIPTS);
    }
    if (ImGui::MenuItem("Build Game", "F8", false, state.project && !IsBuilding()))
    {
        QueueTask(state, ToolTaskKind::BUILD_GAME);
    }
    if (ImGui::MenuItem("Cancel Build", nullptr, false, IsBuilding()))
    {
        CancelTasks(state);
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Play", "Ctrl+P", false, supported && configured && !game.IsRunning() && !IsBuilding()))
    {
        ui.playRequest = GetPlayValues(state, std::nullopt);
    }
    if (ImGui::MenuItem(game.IsPaused() ? "Resume" : "Pause", "Ctrl+Shift+P", false, game.IsRunning()))
    {
        game.SetPaused(!game.IsPaused());
        EDITOR_LOG(state, LogLevel::INFO, game.IsPaused() ? "Paused the game" : "Resumed the game");
    }
    if (ImGui::MenuItem("Stop", "Ctrl+P", false, game.IsRunning()))
    {
        ui.gameStopRequested = true;
        game.Stop();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Game Settings..."))
    {
        ui.showSettings = true;
    }
    if (!supported)
    {
        ImGui::TextDisabled("Starting a game needs the desktop editor");
    }
    else if (!configured)
    {
        ImGui::TextDisabled("Choose the game's executable in Settings first");
    }
    else
    {
        ImGui::TextDisabled("Right click in the Scene view: Play From Here");
    }
    ImGui::EndMenu();
}

void EditorUi::DrawGameSettings(EditorState &state)
{
    ImGui::SeparatorText("Game (Play)");
    if (!GameProcess::IsSupported())
    {
        ImGui::TextWrapped("Starting a game needs the desktop editor.");
        return;
    }
    auto &game_settings = GetGameLaunchSettings(state);
    Bool changed = false;
    const auto path_input = [&](const Char *label, std::filesystem::path &path, const Char *hint)
    {
        std::string text = path.string();
        ImGui::SetNextItemWidth(-110.0f);
        if (ImGui::InputTextWithHint(label, hint, &text))
        {
            path = text;
        }
        changed = changed || ImGui::IsItemDeactivatedAfterEdit();
    };
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Executable");
    path_input("##game_executable", game_settings.executable, "e.g. ../small-cap/build-linux/Release/small-cap");
    ImGui::SameLine();
    if (ImGui::Button("Browse..."))
    {
        ui.fileBrowserPurpose = FileBrowserPurpose::CHOOSE_GAME_EXECUTABLE;
        const auto start = game_settings.executable.empty() ? host::GetWorkDirectory() : game_settings.executable.parent_path();
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Choose Game Executable", start, "");
    }
    ImGui::TextUnformatted("Working folder");
    path_input("##game_working_directory", game_settings.workingDirectory, "empty: the executable's folder");
    ImGui::TextUnformatted("Arguments");
    ImGui::SetNextItemWidth(-110.0f);
    ImGui::InputTextWithHint("##game_arguments", "e.g. --level ${map}", &game_settings.arguments);
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();

    ImGui::TextUnformatted("Environment (one NAME=value per line)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::BeginCombo("##game_preset", "Use preset", ImGuiComboFlags_HeightSmall))
    {
        for (const auto &preset : GetGamePresets())
        {
            if (ImGui::Selectable(preset.name))
            {
                game_settings.environment = preset.environment;
                changed = true;
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", preset.description);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::InputTextMultiline("##game_environment", &game_settings.environment, ImVec2(-110.0f, ImGui::GetTextLineHeight() * 5.0f));
    changed = changed || ImGui::IsItemDeactivatedAfterEdit();
    changed = ImGui::Checkbox("Save the scene before playing", &game_settings.saveBeforePlay) || changed;
    ImGui::TextDisabled("Placeholders: ${map} ${mapFile} ${tileX} ${tileY} ${mapX} ${mapY} ${x} ${y} ${scene}");
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip(
            "${map}: the Tiled map's name (clicked, else selected entity's, else the scene's first)\n"
            "${tileX} ${tileY}: the clicked point in map tiles (Play From Here)\n"
            "An argument or line whose placeholder has no value is left out."
        );
    }
    if (changed)
    {
        SaveSettings(state);
        SaveOpenProject(state);
    }
}

void EditorUi::StartGame(EditorState &state, const PlayValues &values)
{
    if (game.IsRunning())
    {
        EDITOR_LOG(state, LogLevel::WARNING, "The game is already running");
        return;
    }
    if (GetGameLaunchSettings(state).executable.empty())
    {
        ui.showSettings = true;
        EDITOR_LOG(state, LogLevel::WARNING, "Choose the game's executable in Settings > Game first");
        return;
    }
    if (GetGameLaunchSettings(state).saveBeforePlay && state.isDirty && !state.scenePath.empty())
    {
        SaveScene(state, state.scenePath);
    }
    std::vector<std::string> warnings;
    const GameLaunch launch = BuildGameLaunch(GetGameLaunchSettings(state), values, warnings);
    for (const auto &warning : warnings)
    {
        EDITOR_LOG(state, LogLevel::WARNING, "Play: " + warning);
    }
    std::string error;
    if (!game.Start(launch.executable, launch.arguments, launch.workingDirectory, launch.environment, error))
    {
        EDITOR_LOG(state, LogLevel::ERROR, "Cannot start the game: " + error);
        return;
    }
    std::string summary = "Started " + launch.executable.filename().string();
    for (const auto &argument : launch.arguments)
    {
        summary += " " + argument;
    }
    for (const auto &[name, value] : launch.environment)
    {
        summary += " " + name + "=" + value;
    }
    EDITOR_LOG(state, LogLevel::INFO, summary);
    ui.showLog = true;
}

void EditorUi::PollGame(EditorState &state)
{
    const Bool was_running = game.IsRunning();
    game.Poll(
        [&](const std::string &line)
        {
            Diagnostic diagnostic = ParseDiagnostic(line, {});
            MapScriptPosition(state, diagnostic);
            EDITOR_LOG(state, diagnostic.level, "[game] " + diagnostic.message, diagnostic.file, diagnostic.line);
        }
    );
    if (was_running && !game.IsRunning())
    {
        const Int32 code = game.GetExitCode().value_or(0);
        if (ui.gameStopRequested)
        {
            EDITOR_LOG(state, LogLevel::INFO, "Stopped the game");
        }
        else
        {
            EDITOR_LOG(state, code == 0 ? LogLevel::INFO : LogLevel::WARNING, "The game exited with code " + std::to_string(code));
        }
        ui.gameStopRequested = false;
    }
}
} // namespace editor
