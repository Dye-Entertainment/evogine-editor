#pragma once
#include "ui_state.h"
#include "platform/game_process.h"
#include "project/project.h"

#include "compiled/warning_off.h"
#include <deque>
#include <optional>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
struct EditorState;

class EditorUi final
{
  public:
    void Draw(EditorState &state);
    void RequestQuit(EditorState &state);

  private:
    void DrawDockSpace();
    void DrawMenuBar(EditorState &state);
    void DrawStatusBar(EditorState &state);
    void DrawLogPanel(EditorState &state);
    void DrawSettingsWindow(EditorState &state);
    void DrawShortcutsWindow();
    void DrawUnsavedChangesPopup(EditorState &state);
    void DrawFileBrowser(EditorState &state);
    void DrawBrowserFileMenuItems(EditorState &state);
    void PollLocalFolder(EditorState &state);
    void HandleShortcuts(EditorState &state);
    void RunOrConfirm(EditorState &state, const PendingAction action);
    void ExecutePendingAction(EditorState &state);
    void BeginOpenScene(EditorState &state);
    void BeginSaveSceneAs(EditorState &state);
    Bool SaveCurrentScene(EditorState &state);
    void DrawGameMenu(EditorState &state);
    void DrawGameSettings(EditorState &state);
    void StartGame(EditorState &state, const PlayValues &values);
    void PollGame(EditorState &state);

    // Projects, scripts and builds (project_ui.cpp)
    enum class ToolTaskKind : UInt8
    {
        COMPILE_SCRIPTS,
        BUILD_GAME,
        PLAY
    };
    struct ToolTask
    {
        ToolTaskKind kind{ToolTaskKind::PLAY};
        PlayValues values;
    };
    void DrawProjectMenuItems(EditorState &state);
    void DrawProjectWindow(EditorState &state);
    void DrawScriptsPanel(EditorState &state);
    void DrawAssetsPanel(EditorState &state);
    void DrawAssetFolder(EditorState &state, const std::filesystem::path &folder, const Int32 depth);
    // With a content filter, an atlas shows open with only its sprites and animations that match
    void DrawAssetFolderMenu(const std::filesystem::path &folder);
    void DrawAssetFile(EditorState &state, const std::filesystem::path &file, const std::string &contentFilter = {});
    void ActivateAsset(EditorState &state, const std::filesystem::path &file);
    void DrawNewProjectPopup(EditorState &state);
    // Play, after building what the project's buildBeforePlay asks for
    void RequestPlay(EditorState &state, const PlayValues &values);
    void QueueTask(EditorState &state, const ToolTaskKind kind, const PlayValues &values = {});
    void PollTasks(EditorState &state);
    Bool IsBuilding() const;
    void CancelTasks(EditorState &state);
    void OpenInCodeEditor(EditorState &state, const std::filesystem::path &file, const Int32 line);
    void RefreshScriptClasses(EditorState &state, const Bool force);

    UiState ui;
    GameProcess game;
    GameProcess tool;
    GameProcess opener;
    std::deque<ToolTask> tasks;
    std::optional<ToolTask> runningTask;
    std::filesystem::path runningTaskDirectory;
    Double runningTaskStart{0.0};
    Int32 runningTaskErrors{0};
    std::vector<ScriptClass> scriptClasses;
    Double scriptsScannedAt{-1000.0};
};
} // namespace editor
