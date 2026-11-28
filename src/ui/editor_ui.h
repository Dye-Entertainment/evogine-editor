#pragma once
#include "ui_state.h"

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

    UiState ui;
};
} // namespace editor
