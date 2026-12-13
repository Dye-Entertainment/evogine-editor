#include "editor_state_utils.h"
#include "scene/editor_scene_utils.h"
#include "scene/scene_serializer.h"
#include "utils/logger.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <fstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
void RestoreSnapshot(EditorState &state, const UndoEntry &entry)
{
    std::vector<std::string> warnings;
    std::string error;
    auto scene = DeserializeScene(entry.scene, state.registry, warnings, error);
    if (!scene)
    {
        Log(state, LogLevel::ERROR, "Undo snapshot could not be restored: " + error);
        return;
    }
    state.scene = std::move(*scene);
    state.selection = FindEntity(state.scene, entry.selection) ? entry.selection : NO_ENTITY;
}

UndoEntry TakeSnapshot(const EditorState &state, const std::string &label)
{
    return UndoEntry{label, SerializeScene(state.scene, state.registry), state.selection};
}

void PushUndoEntry(EditorState &state, UndoEntry entry)
{
    state.history.undoStack.push_back(std::move(entry));
    if (state.history.undoStack.size() > MAX_UNDO_ENTRIES)
    {
        state.history.undoStack.erase(state.history.undoStack.begin());
    }
    state.history.redoStack.clear();
}
} // namespace

void Log(EditorState &state, const LogLevel level, const std::string &message)
{
    state.log.push_back({level, message, state.time});
    if (state.log.size() > MAX_LOG_ENTRIES)
    {
        state.log.pop_front();
    }
    switch (level)
    {
    case LogLevel::INFO:
        LOGINFO("%s", message.c_str());
        break;
    case LogLevel::WARNING:
        LOGWARNING("%s", message.c_str());
        break;
    case LogLevel::ERROR:
        LOGERROR("%s", message.c_str());
        break;
    }
}

void MarkDirty(EditorState &state)
{
    state.isDirty = true;
}

void RecordUndo(EditorState &state, const std::string &label)
{
    state.history.pendingEdit.reset();
    PushUndoEntry(state, TakeSnapshot(state, label));
    MarkDirty(state);
}

void BeginContinuousEdit(EditorState &state, const std::string &label)
{
    if (!state.history.pendingEdit)
    {
        state.history.pendingEdit = TakeSnapshot(state, label);
    }
}

void EndContinuousEdit(EditorState &state, const Bool changed)
{
    if (!state.history.pendingEdit)
    {
        return;
    }
    if (changed)
    {
        PushUndoEntry(state, std::move(*state.history.pendingEdit));
        MarkDirty(state);
    }
    state.history.pendingEdit.reset();
}

Bool Undo(EditorState &state)
{
    if (state.history.undoStack.empty())
    {
        return false;
    }
    UndoEntry entry = std::move(state.history.undoStack.back());
    state.history.undoStack.pop_back();
    state.history.redoStack.push_back(TakeSnapshot(state, entry.label));
    RestoreSnapshot(state, entry);
    MarkDirty(state);
    Log(state, LogLevel::INFO, "Undo: " + entry.label);
    return true;
}

Bool Redo(EditorState &state)
{
    if (state.history.redoStack.empty())
    {
        return false;
    }
    UndoEntry entry = std::move(state.history.redoStack.back());
    state.history.redoStack.pop_back();
    state.history.undoStack.push_back(TakeSnapshot(state, entry.label));
    RestoreSnapshot(state, entry);
    MarkDirty(state);
    Log(state, LogLevel::INFO, "Redo: " + entry.label);
    return true;
}

void NewScene(EditorState &state)
{
    state.scene = EditorScene{};
    state.scenePath.clear();
    state.selection = NO_ENTITY;
    state.history = UndoHistory{};
    state.isDirty = false;
    Log(state, LogLevel::INFO, "New scene");
}

namespace
{
// A 'templates' folder next to a scene holds that project's component templates: register it
// before loading so the scene's components resolve.
void AddSceneTemplateDirectory(EditorState &state, const std::filesystem::path &scene_path)
{
    const auto directory = std::filesystem::absolute(scene_path).parent_path() / "templates";
    std::error_code error_code;
    if (!std::filesystem::is_directory(directory, error_code) || !state.registry.AddDirectory(directory, false))
    {
        return;
    }
    state.settings.projectTemplateDirectories.push_back(directory);
    SaveSettings(state);
    ReloadTemplates(state);
    Log(state, LogLevel::INFO, "Added template folder " + directory.string());
}
} // namespace

Bool OpenScene(EditorState &state, const std::filesystem::path &path)
{
    AddSceneTemplateDirectory(state, path);
    std::vector<std::string> warnings;
    std::string error;
    auto scene = LoadSceneFile(path, state.registry, warnings, error);
    if (!scene)
    {
        Log(state, LogLevel::ERROR, "Failed to open " + path.string() + ": " + error);
        return false;
    }
    for (const auto &warning : warnings)
    {
        Log(state, LogLevel::WARNING, path.filename().string() + ": " + warning);
    }
    state.scene = std::move(*scene);
    state.scenePath = std::filesystem::absolute(path);
    state.selection = NO_ENTITY;
    state.history = UndoHistory{};
    state.isDirty = false;
    AddRecentScene(state, state.scenePath);
    Log(state, LogLevel::INFO, "Opened " + state.scenePath.string());
    return true;
}

Bool SaveScene(EditorState &state, const std::filesystem::path &path)
{
    std::string error;
    if (!SaveSceneFile(state.scene, state.registry, path, error))
    {
        Log(state, LogLevel::ERROR, "Failed to save: " + error);
        return false;
    }
    state.scenePath = std::filesystem::absolute(path);
    state.isDirty = false;
    AddRecentScene(state, state.scenePath);
    Log(state, LogLevel::INFO, "Saved " + state.scenePath.string());
    return true;
}

void ConfigureTemplateDirectories(
    EditorState &state, const std::vector<std::filesystem::path> &engine_directories
)
{
    std::vector<TemplateDirectory> directories;
    for (const auto &directory : engine_directories)
    {
        directories.push_back({directory, true});
    }
    for (const auto &directory : state.settings.projectTemplateDirectories)
    {
        directories.push_back({directory, false});
    }
    state.registry.SetDirectories(directories);
}

void ReloadTemplates(EditorState &state)
{
    const nlohmann::json snapshot = SerializeScene(state.scene, state.registry);

    state.registry.Reload();

    std::vector<std::string> warnings;
    std::string error;
    if (auto scene = DeserializeScene(snapshot, state.registry, warnings, error))
    {
        state.scene = std::move(*scene);
    }
    if (!FindEntity(state.scene, state.selection))
    {
        state.selection = NO_ENTITY;
    }
    for (const auto &load_error : state.registry.GetLoadErrors())
    {
        Log(state, LogLevel::ERROR, load_error.path.string() + ": " + load_error.message);
    }
    for (const auto &warning : warnings)
    {
        Log(state, LogLevel::WARNING, warning);
    }
    Log(state, LogLevel::INFO,
        "Loaded " + std::to_string(state.registry.GetTemplates().size()) + " component templates from " +
            std::to_string(state.registry.GetDirectories().size()) + " folders");
}

void PollTemplateChanges(EditorState &state)
{
    if (!state.autoReloadTemplates || state.time - state.lastTemplatePoll < 1.0)
    {
        return;
    }
    state.lastTemplatePoll = state.time;
    if (state.registry.HasChangesOnDisk())
    {
        Log(state, LogLevel::INFO, "Template files changed on disk, reloading");
        ReloadTemplates(state);
    }
}

void LoadSettings(EditorState &state, const std::filesystem::path &path)
{
    state.settings = EditorSettings{};
    state.settings.settingsPath = path;
    std::ifstream stream(path);
    if (!stream.is_open())
    {
        return;
    }
    try
    {
        nlohmann::json json;
        stream >> json;
        for (const auto &directory : json.value("templateDirectories", std::vector<std::string>{}))
        {
            state.settings.projectTemplateDirectories.emplace_back(directory);
        }
        for (const auto &scene : json.value("recentScenes", std::vector<std::string>{}))
        {
            state.settings.recentScenes.emplace_back(scene);
        }
        state.settings.newTemplateDirectory = json.value("newTemplateDirectory", std::string{});
        state.autoReloadTemplates = json.value("autoReloadTemplates", true);
        if (const auto game = json.find("game"); game != json.end() && game->is_object())
        {
            auto &launch = state.settings.game;
            launch.executable = game->value("executable", std::string{});
            launch.workingDirectory = game->value("workingDirectory", std::string{});
            launch.arguments = game->value("arguments", std::string{});
            launch.environment = game->value("environment", std::string{});
            launch.saveBeforePlay = game->value("saveBeforePlay", true);
        }
    }
    catch (const std::exception &exception)
    {
        Log(state, LogLevel::WARNING, "Ignoring invalid settings file " + path.string() + ": " + exception.what());
    }
}

void SaveSettings(const EditorState &state)
{
    if (state.settings.settingsPath.empty())
    {
        return;
    }
    nlohmann::json json;
    std::vector<std::string> directories;
    for (const auto &directory : state.settings.projectTemplateDirectories)
    {
        directories.push_back(directory.string());
    }
    std::vector<std::string> recent;
    for (const auto &scene : state.settings.recentScenes)
    {
        recent.push_back(scene.string());
    }
    json["templateDirectories"] = directories;
    json["recentScenes"] = recent;
    json["newTemplateDirectory"] = state.settings.newTemplateDirectory.string();
    json["autoReloadTemplates"] = state.autoReloadTemplates;
    json["game"] = {
        {"executable", state.settings.game.executable.string()},
        {"workingDirectory", state.settings.game.workingDirectory.string()},
        {"arguments", state.settings.game.arguments},
        {"environment", state.settings.game.environment},
        {"saveBeforePlay", state.settings.game.saveBeforePlay},
    };
    std::ofstream stream(state.settings.settingsPath, std::ios::trunc);
    if (stream.is_open())
    {
        stream << json.dump(2) << '\n';
    }
}

void AddRecentScene(EditorState &state, const std::filesystem::path &path)
{
    auto &recent = state.settings.recentScenes;
    recent.erase(std::remove(recent.begin(), recent.end(), path), recent.end());
    recent.insert(recent.begin(), path);
    if (recent.size() > MAX_RECENT_SCENES)
    {
        recent.resize(MAX_RECENT_SCENES);
    }
    SaveSettings(state);
}

std::filesystem::path GetDefaultNewTemplateDirectory(const EditorState &state)
{
    if (!state.settings.newTemplateDirectory.empty())
    {
        return state.settings.newTemplateDirectory;
    }
    for (const auto &directory : state.registry.GetDirectories())
    {
        if (!directory.isEngine)
        {
            return directory.path;
        }
    }
    return std::filesystem::current_path() / "templates";
}

std::string GetSceneDisplayName(const EditorState &state)
{
    std::string name = state.scenePath.empty() ? "Untitled" : state.scenePath.filename().string();
    return state.isDirty ? name + " *" : name;
}
} // namespace editor
