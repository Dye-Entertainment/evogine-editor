#pragma once
#include "editor_state.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
constexpr size_t MAX_UNDO_ENTRIES = 200;
constexpr size_t MAX_LOG_ENTRIES = 500;
constexpr size_t MAX_RECENT_SCENES = 10;

void Log(EditorState &state, const LogLevel level, const std::string &message);
void Log(EditorState &state, const LogLevel level, const std::string &message, const std::filesystem::path &file, const Int32 line);

void RecordUndo(EditorState &state, const std::string &label);
void BeginContinuousEdit(EditorState &state, const std::string &label);
void EndContinuousEdit(EditorState &state, const Bool changed);
Bool Undo(EditorState &state);
Bool Redo(EditorState &state);
void MarkDirty(EditorState &state);

// Selection: Select makes one entity the whole selection (NO_ENTITY clears it), ToggleSelected
// adds or removes one (Ctrl+click), and the roots are the selected entities without a selected
// ancestor, the primary first: the ones that move, delete and duplicate as a group
void Select(EditorState &state, const EntityId id);
void ToggleSelected(EditorState &state, const EntityId id);
Bool IsSelected(const EditorState &state, const EntityId id);
std::vector<EntityId> GetSelectedRoots(const EditorState &state);

void NewScene(EditorState &state);
Bool OpenScene(EditorState &state, const std::filesystem::path &path);
Bool SaveScene(EditorState &state, const std::filesystem::path &path);

void ConfigureTemplateDirectories(EditorState &state, const std::vector<std::filesystem::path> &engine_directories);
void ReloadTemplates(EditorState &state);
void PollTemplateChanges(EditorState &state);

void LoadSettings(EditorState &state, const std::filesystem::path &path);
void SaveSettings(const EditorState &state);
void AddRecentScene(EditorState &state, const std::filesystem::path &path);
std::filesystem::path GetDefaultNewTemplateDirectory(const EditorState &state);
std::string GetSceneDisplayName(const EditorState &state);

// Projects
Bool OpenProject(EditorState &state, const std::filesystem::path &path);
void CloseProject(EditorState &state);
void AddRecentProject(EditorState &state, const std::filesystem::path &path);
// The Play settings in use: the project's when one is open, else the editor settings'
const GameLaunchSettings &GetGameLaunchSettings(const EditorState &state);
GameLaunchSettings &GetGameLaunchSettings(EditorState &state);
// Writes the open project (after editing its settings)
Bool SaveOpenProject(EditorState &state);
// A text path as it is written into components (game://..., relative to the scene, or absolute)
std::filesystem::path ResolveScenePath(const EditorState &state, const std::string &text);
// The way to write a file into a component: its mount path inside the project, else relative to
// the scene's folder
std::string ToComponentPath(const EditorState &state, const std::filesystem::path &file);
} // namespace editor
