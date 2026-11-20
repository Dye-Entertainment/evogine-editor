#pragma once
#include "component_template.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
struct TemplateDirectory
{
    std::filesystem::path path;
    Bool isEngine{false};
};

struct TemplateLoadError
{
    std::filesystem::path path;
    std::string message;
};

class TemplateRegistry final
{
  public:
    void SetDirectories(const std::vector<TemplateDirectory> &directories);
    Bool AddDirectory(const std::filesystem::path &path, const Bool is_engine);
    void RemoveDirectory(const std::filesystem::path &path);
    const std::vector<TemplateDirectory> &GetDirectories() const;

    void Reload();
    Bool HasChangesOnDisk() const;

    const ComponentTemplate *Find(const std::string &name) const;
    const std::vector<ComponentTemplate> &GetTemplates() const;
    const std::vector<TemplateLoadError> &GetLoadErrors() const;
    UInt64 GetGeneration() const;

  private:
    using FileSnapshot = std::map<std::filesystem::path, std::filesystem::file_time_type>;

    FileSnapshot TakeSnapshot() const;

    std::vector<TemplateDirectory> directories;
    std::vector<ComponentTemplate> templates;
    std::map<std::string, size_t> templateIndices;
    std::vector<TemplateLoadError> loadErrors;
    FileSnapshot snapshot;
    UInt64 generation{0};
};
} // namespace editor
