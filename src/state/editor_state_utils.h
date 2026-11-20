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

void RecordUndo(EditorState &state, const std::string &label);
void BeginContinuousEdit(EditorState &state, const std::string &label);
void EndContinuousEdit(EditorState &state, const Bool changed);
Bool Undo(EditorState &state);
Bool Redo(EditorState &state);
void MarkDirty(EditorState &state);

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
} // namespace editor
