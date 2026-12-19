#pragma once
#include "scene/editor_scene.h"
#include "templates/template_registry.h"

#include "compiled/warning_off.h"
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
enum class LogLevel : UInt8
{
    INFO,
    WARNING,
    ERROR
};

struct LogEntry
{
    LogLevel level{LogLevel::INFO};
    std::string message;
    Double timestamp{0.0};
    // Where the message points to (a compiler error), opened by double-clicking the entry
    std::filesystem::path file;
    Int32 line{0};
};

struct Project;

struct UndoEntry
{
    std::string label;
    nlohmann::json scene;
    EntityId selection{NO_ENTITY};
    std::vector<EntityId> extraSelection;
};

struct UndoHistory
{
    std::vector<UndoEntry> undoStack;
    std::vector<UndoEntry> redoStack;
    std::optional<UndoEntry> pendingEdit;
};

// How Play starts the game. Arguments and environment values may use placeholders, see
// play_utils.h
struct GameLaunchSettings
{
    std::filesystem::path executable;
    // Empty: the executable's folder
    std::filesystem::path workingDirectory;
    std::string arguments;
    // One NAME=value per line
    std::string environment;
    Bool saveBeforePlay{true};
};

struct EditorSettings
{
    std::filesystem::path settingsPath;
    std::vector<std::filesystem::path> projectTemplateDirectories;
    std::filesystem::path newTemplateDirectory;
    std::vector<std::filesystem::path> recentScenes;
    std::vector<std::filesystem::path> recentProjects;
    GameLaunchSettings game;
};

struct EditorState
{
    TemplateRegistry registry;
    // The open game project, if any: its template folders, asset mounts, scripts and build
    std::shared_ptr<Project> project;
    // Engine template folders (baked in at configure time), kept to rebuild the folder list
    std::vector<std::filesystem::path> engineTemplateDirectories;
    EditorScene scene;
    std::filesystem::path scenePath;
    Bool isDirty{false};
    // The primary selection, shown in the Inspector
    EntityId selection{NO_ENTITY};
    // Entities Ctrl+clicked into the selection besides the primary one
    std::vector<EntityId> extraSelection;
    UndoHistory history;
    EditorSettings settings;
    std::deque<LogEntry> log;
    Double time{0.0};
    Double lastTemplatePoll{0.0};
    Bool autoReloadTemplates{true};
    Bool quitRequested{false};
    Bool quitConfirmed{false};
    std::string focusTemplateName;
};
} // namespace editor
