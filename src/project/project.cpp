#include "project.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
std::filesystem::path Absolute(const std::filesystem::path &root, const std::string &text)
{
    if (text.empty())
    {
        return {};
    }
    const std::filesystem::path path(text);
    std::error_code error_code;
    const auto joined = path.is_absolute() ? path : root / path;
    return std::filesystem::weakly_canonical(joined, error_code);
}

std::string Relative(const std::filesystem::path &root, const std::filesystem::path &path)
{
    if (path.empty())
    {
        return {};
    }
    std::error_code error_code;
    const auto relative = std::filesystem::relative(path, root, error_code);
    return error_code || relative.empty() ? path.generic_string() : relative.generic_string();
}

ProjectCommand ReadCommand(const nlohmann::json &json, const Char *key, const std::filesystem::path &root)
{
    ProjectCommand command;
    const auto found = json.find(key);
    if (found == json.end() || !found->is_object())
    {
        return command;
    }
    command.command = found->value("command", std::string{});
    command.workingDirectory = Absolute(root, found->value("workingDirectory", std::string{"."}));
    return command;
}

nlohmann::json WriteCommand(const ProjectCommand &command, const std::filesystem::path &root)
{
    return {{"command", command.command}, {"workingDirectory", Relative(root, command.workingDirectory)}};
}

const std::vector<std::pair<BuildBeforePlay, const Char *>> BUILD_BEFORE_PLAY_NAMES = {
    {BuildBeforePlay::NOTHING, "nothing"},
    {BuildBeforePlay::SCRIPTS, "scripts"},
    {BuildBeforePlay::GAME, "game"},
};
} // namespace

std::optional<Project> LoadProject(const std::filesystem::path &path, std::string &error)
{
    std::ifstream stream(path);
    if (!stream.is_open())
    {
        error = "cannot read " + path.string();
        return std::nullopt;
    }
    nlohmann::json json;
    try
    {
        stream >> json;
    }
    catch (const std::exception &exception)
    {
        error = std::string("invalid JSON: ") + exception.what();
        return std::nullopt;
    }
    if (!json.is_object() || json.value("format", std::string{}) != PROJECT_FORMAT_NAME)
    {
        error = std::string("not an evogine project (\"format\" must be \"") + PROJECT_FORMAT_NAME + "\")";
        return std::nullopt;
    }
    if (json.value("version", 0) > PROJECT_FORMAT_VERSION)
    {
        error = "the project was written by a newer editor (version " + std::to_string(json.value("version", 0)) + ")";
        return std::nullopt;
    }
    Project project;
    std::error_code error_code;
    project.path = std::filesystem::weakly_canonical(std::filesystem::absolute(path), error_code);
    project.root = project.path.parent_path();
    const auto &root = project.root;
    try
    {
        project.name = json.value("name", project.path.stem().stem().string());
        if (const auto mounts = json.find("mounts"); mounts != json.end() && mounts->is_object())
        {
            for (const auto &[mount, folder] : mounts->items())
            {
                project.mounts[mount] = Absolute(root, folder.get<std::string>());
            }
        }
        for (const auto &folder : json.value("templateFolders", std::vector<std::string>{}))
        {
            project.templateFolders.push_back(Absolute(root, folder));
        }
        project.scenesFolder = Absolute(root, json.value("scenesFolder", std::string{}));
        project.prefabsFolder = Absolute(root, json.value("prefabsFolder", std::string{}));
        project.scriptsFolder = Absolute(root, json.value("scriptsFolder", std::string{}));
        project.systemsPackage = json.value("systemsPackage", std::string{"game.systems"});
        project.startScene = Absolute(root, json.value("startScene", std::string{}));
        project.compileScripts = ReadCommand(json, "compileScripts", root);
        project.buildGame = ReadCommand(json, "buildGame", root);
        const std::string before = json.value("buildBeforePlay", std::string{"scripts"});
        for (const auto &[value, name] : BUILD_BEFORE_PLAY_NAMES)
        {
            if (before == name)
            {
                project.buildBeforePlay = value;
            }
        }
        if (const auto game = json.find("game"); game != json.end() && game->is_object())
        {
            project.game.executable = Absolute(root, game->value("executable", std::string{}));
            project.game.workingDirectory = Absolute(root, game->value("workingDirectory", std::string{}));
            project.game.arguments = game->value("arguments", std::string{});
            project.game.environment = game->value("environment", std::string{});
            project.game.saveBeforePlay = game->value("saveBeforePlay", true);
        }
        project.codeEditor = json.value("codeEditor", std::string{});
        if (const auto view = json.find("cameraView"); view != json.end() && view->is_array() && view->size() == 2)
        {
            project.viewWidth = (*view)[0].get<Float>();
            project.viewHeight = (*view)[1].get<Float>();
        }
    }
    catch (const std::exception &exception)
    {
        error = std::string("invalid project: ") + exception.what();
        return std::nullopt;
    }
    return project;
}

Bool SaveProject(const Project &project, std::string &error)
{
    const auto &root = project.root;
    nlohmann::json json;
    json["format"] = PROJECT_FORMAT_NAME;
    json["version"] = PROJECT_FORMAT_VERSION;
    json["name"] = project.name;
    nlohmann::json mounts = nlohmann::json::object();
    for (const auto &[mount, folder] : project.mounts)
    {
        mounts[mount] = Relative(root, folder);
    }
    json["mounts"] = mounts;
    std::vector<std::string> templates;
    for (const auto &folder : project.templateFolders)
    {
        templates.push_back(Relative(root, folder));
    }
    json["templateFolders"] = templates;
    json["scenesFolder"] = Relative(root, project.scenesFolder);
    json["prefabsFolder"] = Relative(root, project.prefabsFolder);
    json["scriptsFolder"] = Relative(root, project.scriptsFolder);
    json["systemsPackage"] = project.systemsPackage;
    json["startScene"] = Relative(root, project.startScene);
    json["compileScripts"] = WriteCommand(project.compileScripts, root);
    json["buildGame"] = WriteCommand(project.buildGame, root);
    for (const auto &[value, name] : BUILD_BEFORE_PLAY_NAMES)
    {
        if (value == project.buildBeforePlay)
        {
            json["buildBeforePlay"] = name;
        }
    }
    json["game"] = {
        {"executable", Relative(root, project.game.executable)},
        {"workingDirectory", Relative(root, project.game.workingDirectory)},
        {"arguments", project.game.arguments},
        {"environment", project.game.environment},
        {"saveBeforePlay", project.game.saveBeforePlay},
    };
    json["codeEditor"] = project.codeEditor;
    if (project.viewWidth > 0.0f && project.viewHeight > 0.0f)
    {
        json["cameraView"] = {project.viewWidth, project.viewHeight};
    }
    std::ofstream stream(project.path, std::ios::trunc);
    if (!stream.is_open())
    {
        error = "cannot write " + project.path.string();
        return false;
    }
    stream << json.dump(2) << '\n';
    return true;
}

std::filesystem::path ResolveAssetPath(
    const Project *project, const std::filesystem::path &base_directory, const std::string &text
)
{
    const auto separator = text.find("://");
    if (separator != std::string::npos)
    {
        const std::string mount = text.substr(0, separator);
        const std::filesystem::path inside(text.substr(separator + 3));
        if (project)
        {
            if (const auto found = project->mounts.find(mount); found != project->mounts.end())
            {
                return found->second / inside;
            }
        }
        return inside.is_absolute() ? inside : base_directory / inside;
    }
    const std::filesystem::path path(text);
    return path.is_absolute() ? path : base_directory / path;
}

std::optional<std::string> ToAssetPath(const Project &project, const std::filesystem::path &file)
{
    std::error_code error_code;
    const auto canonical = std::filesystem::weakly_canonical(file, error_code);
    for (const auto &[mount, folder] : project.mounts)
    {
        const auto relative = std::filesystem::relative(canonical, folder, error_code);
        if (error_code || relative.empty() || relative.native().rfind("..", 0) == 0)
        {
            continue;
        }
        return mount + "://" + relative.generic_string();
    }
    return std::nullopt;
}

std::vector<ScriptClass> ScanScriptClasses(const Project &project)
{
    std::vector<ScriptClass> classes;
    std::error_code error_code;
    if (project.scriptsFolder.empty() || !std::filesystem::is_directory(project.scriptsFolder, error_code))
    {
        return classes;
    }
    static const std::regex PACKAGE(R"(^\s*package\s+([A-Za-z0-9_.]+)\s*;)");
    static const std::regex CLASS(R"(^\s*(?:@:[^\s]+\s+)*(?:(?:private|final|abstract)\s+)*class\s+([A-Za-z0-9_]+)(?:\s*<[^>]*>)?(?:\s+extends\s+([A-Za-z0-9_.]+))?)");
    std::map<std::string, std::string> parents;
    for (auto it = std::filesystem::recursive_directory_iterator(project.scriptsFolder, error_code);
         !error_code && it != std::filesystem::recursive_directory_iterator(); it.increment(error_code))
    {
        if (!it->is_regular_file() || it->path().extension() != ".hx")
        {
            continue;
        }
        std::ifstream stream(it->path());
        std::string package;
        std::string line;
        Int32 number = 0;
        while (std::getline(stream, line))
        {
            ++number;
            std::smatch match;
            if (package.empty() && std::regex_search(line, match, PACKAGE))
            {
                package = match[1];
            }
            else if (std::regex_search(line, match, CLASS))
            {
                ScriptClass script;
                script.name = package.empty() ? match[1].str() : package + "." + match[1].str();
                script.file = it->path();
                script.line = number;
                std::string parent = match[2];
                if (!parent.empty() && parent.find('.') == std::string::npos && !package.empty() && parent != "System")
                {
                    parent = package + "." + parent;
                }
                parents[script.name] = parent;
                classes.push_back(std::move(script));
            }
        }
    }
    const auto is_system = [&parents](std::string name)
    {
        for (Int32 depth = 0; depth < 16 && !name.empty(); ++depth)
        {
            const auto found = parents.find(name);
            if (found == parents.end())
            {
                return false;
            }
            const std::string &parent = found->second;
            if (parent == "System" || parent == "evogine.ecs.System")
            {
                return true;
            }
            name = parent;
        }
        return false;
    };
    for (auto &script : classes)
    {
        script.isSystem = is_system(script.name);
    }
    std::sort(classes.begin(), classes.end(), [](const ScriptClass &a, const ScriptClass &b) { return a.name < b.name; });
    return classes;
}

std::optional<std::filesystem::path> CreateSystemScript(
    const Project &project, const std::string &class_name, std::string &error
)
{
    static const std::regex NAME(R"(^[A-Z][A-Za-z0-9_]*$)");
    if (!std::regex_match(class_name, NAME))
    {
        error = "a class name starts with an upper-case letter and has only letters, digits and _";
        return std::nullopt;
    }
    if (project.scriptsFolder.empty())
    {
        error = "the project has no scriptsFolder";
        return std::nullopt;
    }
    std::filesystem::path folder = project.scriptsFolder;
    std::stringstream package_stream(project.systemsPackage);
    std::string part;
    while (std::getline(package_stream, part, '.'))
    {
        folder /= part;
    }
    const auto path = folder / (class_name + ".hx");
    std::error_code error_code;
    if (std::filesystem::exists(path, error_code))
    {
        error = path.string() + " already exists";
        return std::nullopt;
    }
    std::filesystem::create_directories(folder, error_code);
    std::ofstream stream(path);
    if (!stream.is_open())
    {
        error = "cannot write " + path.string();
        return std::nullopt;
    }
    stream << "package " << project.systemsPackage << ";\n\n"
           << "import evogine.ecs.System;\n\n"
           << "class " << class_name << " extends System {\n"
           << "\t/** Once the scene has all its systems **/\n"
           << "\toverride function added():Void {}\n\n"
           << "\t/** Every tick, in the scene's order **/\n"
           << "\toverride function update(dt:Float):Void {}\n\n"
           << "\t/** Before the scene goes away **/\n"
           << "\toverride function removed():Void {}\n"
           << "}\n";
    return path;
}
} // namespace editor
