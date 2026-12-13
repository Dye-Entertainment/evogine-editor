#include "template_registry.h"
#include "component_template_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
std::filesystem::path Normalize(const std::filesystem::path &path)
{
    std::error_code error_code;
    auto absolute = std::filesystem::weakly_canonical(path, error_code);
    return error_code ? path.lexically_normal() : absolute;
}

std::vector<std::filesystem::path> ListTemplateFiles(const std::filesystem::path &directory)
{
    std::vector<std::filesystem::path> files;
    std::error_code error_code;
    for (const auto &entry : std::filesystem::directory_iterator(directory, error_code))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".json")
        {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}
} // namespace

void TemplateRegistry::SetDirectories(const std::vector<TemplateDirectory> &new_directories)
{
    directories.clear();
    for (const auto &directory : new_directories)
    {
        AddDirectory(directory.path, directory.isEngine);
    }
}

Bool TemplateRegistry::AddDirectory(const std::filesystem::path &path, const Bool is_engine)
{
    const auto normalized = Normalize(path);
    const auto exists = std::any_of(
        directories.begin(), directories.end(),
        [&normalized](const TemplateDirectory &directory) { return directory.path == normalized; }
    );
    if (exists)
    {
        return false;
    }
    directories.push_back({normalized, is_engine});
    std::stable_partition(
        directories.begin(), directories.end(),
        [](const TemplateDirectory &directory) { return directory.isEngine; }
    );
    return true;
}

void TemplateRegistry::RemoveDirectory(const std::filesystem::path &path)
{
    const auto normalized = Normalize(path);
    directories.erase(
        std::remove_if(
            directories.begin(), directories.end(),
            [&normalized](const TemplateDirectory &directory)
            { return directory.path == normalized && !directory.isEngine; }
        ),
        directories.end()
    );
}

const std::vector<TemplateDirectory> &TemplateRegistry::GetDirectories() const
{
    return directories;
}

void TemplateRegistry::Reload()
{
    std::vector<ComponentTemplate> loaded;
    std::map<std::string, size_t> indices;
    std::vector<TemplateLoadError> errors;

    for (const auto &directory : directories)
    {
        std::error_code error_code;
        if (!std::filesystem::is_directory(directory.path, error_code))
        {
            errors.push_back({directory.path, "template directory does not exist"});
            continue;
        }
        for (const auto &file : ListTemplateFiles(directory.path))
        {
            std::string error;
            auto component_template = LoadComponentTemplate(file, error);
            if (!component_template.has_value())
            {
                errors.push_back({file, error});
                continue;
            }
            component_template->isEngineTemplate = directory.isEngine;

            const auto existing = indices.find(component_template->name);
            if (existing != indices.end())
            {
                // Games copy the engine's templates into resources/templates on every build:
                // an unchanged copy is skipped, so the template keeps its original file
                if (component_template->source == loaded[existing->second].source)
                {
                    continue;
                }
                component_template->warnings.push_back(
                    "overrides " + loaded[existing->second].sourcePath.string()
                );
                loaded[existing->second] = std::move(*component_template);
                continue;
            }
            indices[component_template->name] = loaded.size();
            loaded.push_back(std::move(*component_template));
        }
    }

    std::sort(
        loaded.begin(), loaded.end(),
        [](const ComponentTemplate &left, const ComponentTemplate &right)
        { return left.name < right.name; }
    );
    indices.clear();
    for (size_t index = 0; index < loaded.size(); ++index)
    {
        indices[loaded[index].name] = index;
    }

    templates = std::move(loaded);
    templateIndices = std::move(indices);
    loadErrors = std::move(errors);
    snapshot = TakeSnapshot();
    ++generation;
}

Bool TemplateRegistry::HasChangesOnDisk() const
{
    return TakeSnapshot() != snapshot;
}

const ComponentTemplate *TemplateRegistry::Find(const std::string &name) const
{
    const auto it = templateIndices.find(name);
    return it == templateIndices.end() ? nullptr : &templates[it->second];
}

const std::vector<ComponentTemplate> &TemplateRegistry::GetTemplates() const
{
    return templates;
}

const std::vector<TemplateLoadError> &TemplateRegistry::GetLoadErrors() const
{
    return loadErrors;
}

UInt64 TemplateRegistry::GetGeneration() const
{
    return generation;
}

TemplateRegistry::FileSnapshot TemplateRegistry::TakeSnapshot() const
{
    FileSnapshot result;
    for (const auto &directory : directories)
    {
        for (const auto &file : ListTemplateFiles(directory.path))
        {
            std::error_code error_code;
            result[file] = std::filesystem::last_write_time(file, error_code);
        }
    }
    return result;
}
} // namespace editor
