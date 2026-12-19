#include "editor_state_utils.h"
#include "project/project.h"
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
    Select(state, FindEntity(state.scene, entry.selection) ? entry.selection : NO_ENTITY);
    for (const auto id : entry.extraSelection)
    {
        if (state.selection != NO_ENTITY && FindEntity(state.scene, id))
        {
            state.extraSelection.push_back(id);
        }
    }
}

UndoEntry TakeSnapshot(const EditorState &state, const std::string &label)
{
    return UndoEntry{label, SerializeScene(state.scene, state.registry), state.selection, state.extraSelection};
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

void Select(EditorState &state, const EntityId id)
{
    state.selection = id;
    state.extraSelection.clear();
}

void ToggleSelected(EditorState &state, const EntityId id)
{
    if (id == NO_ENTITY)
    {
        return;
    }
    auto &extra = state.extraSelection;
    if (const auto it = std::find(extra.begin(), extra.end(), id); it != extra.end())
    {
        extra.erase(it);
        return;
    }
    if (state.selection == id)
    {
        // The next selected entity becomes the primary one
        state.selection = extra.empty() ? NO_ENTITY : extra.front();
        if (!extra.empty())
        {
            extra.erase(extra.begin());
        }
        return;
    }
    if (state.selection != NO_ENTITY)
    {
        extra.push_back(state.selection);
    }
    state.selection = id;
}

Bool IsSelected(const EditorState &state, const EntityId id)
{
    return id != NO_ENTITY && (state.selection == id || std::find(state.extraSelection.begin(), state.extraSelection.end(), id) != state.extraSelection.end());
}

std::vector<EntityId> GetSelectedRoots(const EditorState &state)
{
    std::vector<EntityId> selected;
    if (FindEntity(state.scene, state.selection))
    {
        selected.push_back(state.selection);
    }
    for (const auto id : state.extraSelection)
    {
        if (FindEntity(state.scene, id) && std::find(selected.begin(), selected.end(), id) == selected.end())
        {
            selected.push_back(id);
        }
    }
    std::vector<EntityId> roots;
    for (const auto id : selected)
    {
        const Bool has_selected_ancestor = std::any_of(
            selected.begin(), selected.end(), [&](const EntityId other) { return other != id && IsAncestor(state.scene, other, id); }
        );
        if (!has_selected_ancestor)
        {
            roots.push_back(id);
        }
    }
    return roots;
}

void Log(EditorState &state, const LogLevel level, const std::string &message)
{
    Log(state, level, message, {}, 0);
}

void Log(EditorState &state, const LogLevel level, const std::string &message, const std::filesystem::path &file, const Int32 line)
{
    state.log.push_back({level, message, state.time, file, line});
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
    Select(state, NO_ENTITY);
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
    Select(state, NO_ENTITY);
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
    state.engineTemplateDirectories = engine_directories;
    std::vector<TemplateDirectory> directories;
    for (const auto &directory : engine_directories)
    {
        directories.push_back({directory, true});
    }
    const auto add_project_directory = [&directories](const std::filesystem::path &directory)
    {
        for (const auto &existing : directories)
        {
            if (existing.path == directory)
            {
                return;
            }
        }
        directories.push_back({directory, false});
    };
    for (const auto &directory : state.settings.projectTemplateDirectories)
    {
        add_project_directory(directory);
    }
    if (state.project)
    {
        for (const auto &directory : state.project->templateFolders)
        {
            add_project_directory(directory);
        }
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
        Select(state, NO_ENTITY);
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
        for (const auto &project : json.value("recentProjects", std::vector<std::string>{}))
        {
            state.settings.recentProjects.emplace_back(project);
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
    std::vector<std::string> recent_projects;
    for (const auto &project : state.settings.recentProjects)
    {
        recent_projects.push_back(project.string());
    }
    json["recentProjects"] = recent_projects;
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

Bool OpenProject(EditorState &state, const std::filesystem::path &path)
{
    std::string error;
    auto project = LoadProject(path, error);
    if (!project)
    {
        Log(state, LogLevel::ERROR, "Failed to open project " + path.string() + ": " + error);
        return false;
    }
    state.project = std::make_shared<Project>(std::move(*project));
    ConfigureTemplateDirectories(state, state.engineTemplateDirectories);
    ReloadTemplates(state);
    AddRecentProject(state, state.project->path);
    Log(state, LogLevel::INFO, "Opened project " + state.project->name + " (" + state.project->path.string() + ")");
    for (const auto &[mount, folder] : state.project->mounts)
    {
        std::error_code error_code;
        if (!std::filesystem::is_directory(folder, error_code))
        {
            Log(state, LogLevel::WARNING, "Project mount " + mount + ":// points to a missing folder: " + folder.string());
        }
    }
    std::error_code error_code;
    if (!state.project->startScene.empty() && std::filesystem::is_regular_file(state.project->startScene, error_code))
    {
        OpenScene(state, state.project->startScene);
    }
    return true;
}

void CloseProject(EditorState &state)
{
    if (!state.project)
    {
        return;
    }
    Log(state, LogLevel::INFO, "Closed project " + state.project->name);
    state.project.reset();
    ConfigureTemplateDirectories(state, state.engineTemplateDirectories);
    ReloadTemplates(state);
}

void AddRecentProject(EditorState &state, const std::filesystem::path &path)
{
    auto &recent = state.settings.recentProjects;
    recent.erase(std::remove(recent.begin(), recent.end(), path), recent.end());
    recent.insert(recent.begin(), path);
    if (recent.size() > MAX_RECENT_SCENES)
    {
        recent.resize(MAX_RECENT_SCENES);
    }
    SaveSettings(state);
}

const GameLaunchSettings &GetGameLaunchSettings(const EditorState &state)
{
    return state.project ? state.project->game : state.settings.game;
}

GameLaunchSettings &GetGameLaunchSettings(EditorState &state)
{
    return state.project ? state.project->game : state.settings.game;
}

Bool SaveOpenProject(EditorState &state)
{
    if (!state.project)
    {
        return false;
    }
    std::string error;
    if (!SaveProject(*state.project, error))
    {
        Log(state, LogLevel::ERROR, "Failed to save the project: " + error);
        return false;
    }
    return true;
}

std::filesystem::path ResolveScenePath(const EditorState &state, const std::string &text)
{
    const auto base = state.scenePath.empty() ? std::filesystem::current_path() : state.scenePath.parent_path();
    return ResolveAssetPath(state.project.get(), base, text);
}

std::string ToComponentPath(const EditorState &state, const std::filesystem::path &file)
{
    if (state.project)
    {
        if (const auto asset = ToAssetPath(*state.project, file))
        {
            return *asset;
        }
    }
    if (!state.scenePath.empty())
    {
        std::error_code error_code;
        const auto relative = std::filesystem::relative(file, state.scenePath.parent_path(), error_code);
        if (!error_code && !relative.empty())
        {
            return relative.generic_string();
        }
    }
    return file.generic_string();
}

std::string GetSceneDisplayName(const EditorState &state)
{
    std::string name = state.scenePath.empty() ? "Untitled" : state.scenePath.filename().string();
    return state.isDirty ? name + " *" : name;
}
} // namespace editor
