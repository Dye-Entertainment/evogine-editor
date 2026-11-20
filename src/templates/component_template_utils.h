#pragma once
#include "component_template.h"

#include "compiled/warning_off.h"
#include <optional>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
std::optional<ComponentTemplate> ParseComponentTemplate(
    const nlohmann::json &json, const std::filesystem::path &source_path, std::string &error
);
std::optional<ComponentTemplate>
LoadComponentTemplate(const std::filesystem::path &path, std::string &error);
void FinalizeComponentTemplate(ComponentTemplate &component_template);
Bool WriteFieldDefault(const FieldTemplate &field, Byte *destination, std::string &error);
nlohmann::json ComponentTemplateToJson(const ComponentTemplate &component_template);
Bool SaveComponentTemplate(
    const ComponentTemplate &component_template, const std::filesystem::path &path,
    std::string &error
);
std::string GenerateStructPreview(const ComponentTemplate &component_template);
std::string SnakeToPascal(const std::string &snake);
std::string PascalToSnake(const std::string &pascal);
Bool IsValidIdentifier(const std::string &text);
std::string GetRequiredInclude(const std::string &type_name);
std::vector<std::string> GetMissingIncludes(const ComponentTemplate &component_template);
const FieldTemplate *FindField(const ComponentTemplate &component_template, const std::string &name);
} // namespace editor
