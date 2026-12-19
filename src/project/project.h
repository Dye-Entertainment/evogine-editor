#pragma once
#include "state/editor_state.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
constexpr const Char *PROJECT_FORMAT_NAME = "evogine-project";
constexpr Int32 PROJECT_FORMAT_VERSION = 1;
constexpr const Char *PROJECT_EXTENSION = ".evoproject.json";

// A shell command the project runs (compile the scripts, build the game), with the folder it
// runs in
struct ProjectCommand
{
    std::string command;
    std::filesystem::path workingDirectory;
};

// What Play builds first
enum class BuildBeforePlay : UInt8
{
    NOTHING,
    SCRIPTS,
    GAME
};

// A game project (*.evoproject.json): where its scenes, scripts, templates and assets are, how it
// is built and how it starts. Every path in the file is relative to the file's folder; here they
// are absolute.
struct Project
{
    std::filesystem::path path;
    std::filesystem::path root;
    std::string name;
    // Asset mounts: "game" -> the folder that game:// paths point into
    std::map<std::string, std::filesystem::path> mounts;
    std::vector<std::filesystem::path> templateFolders;
    std::filesystem::path scenesFolder;
    std::filesystem::path prefabsFolder;
    std::filesystem::path scriptsFolder;
    // The package new systems go into, e.g. game.systems
    std::string systemsPackage;
    std::filesystem::path startScene;
    ProjectCommand compileScripts;
    ProjectCommand buildGame;
    BuildBeforePlay buildBeforePlay{BuildBeforePlay::SCRIPTS};
    GameLaunchSettings game;
    // Opens a file at a line: {file} and {line} are replaced; empty uses $VISUAL / $EDITOR / xdg-open
    std::string codeEditor;
    // How much of the scene the game's camera shows, in scene units (0: not drawn in the Scene view)
    Float viewWidth{0.0f};
    Float viewHeight{0.0f};
};

std::optional<Project> LoadProject(const std::filesystem::path &path, std::string &error);
Bool SaveProject(const Project &project, std::string &error);

// A path written in a component (game://sprites/a.json, sprites/a.json, /abs/a.json) as a file:
// a mount resolves through the project, anything else is relative to base_directory
std::filesystem::path ResolveAssetPath(
    const Project *project, const std::filesystem::path &base_directory, const std::string &text
);
// The other way: a file inside a mount as "<mount>://<relative>", nullopt outside every mount
std::optional<std::string> ToAssetPath(const Project &project, const std::filesystem::path &file);

// A Haxe class found in the project's scripts
struct ScriptClass
{
    std::string name;
    std::filesystem::path file;
    Int32 line{0};
    Bool isSystem{false};
};
// Every class in the scripts folder; systems are the ones extending System (directly or through
// another system class of the project)
std::vector<ScriptClass> ScanScriptClasses(const Project &project);

// Creates scripts/<package path>/<name>.hx with an empty system; the error says why not
std::optional<std::filesystem::path> CreateSystemScript(
    const Project &project, const std::string &class_name, std::string &error
);
} // namespace editor
