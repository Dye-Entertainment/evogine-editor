#pragma once
#include "editor_scene.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <optional>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
class TemplateRegistry;
struct ComponentTemplate;
struct FieldTemplate;

constexpr const Char *SCENE_FORMAT_NAME = "evogine-scene";
constexpr Int32 SCENE_FORMAT_VERSION = 1;

nlohmann::json FieldToJson(const FieldTemplate &field, const Byte *component_data);
Bool FieldFromJson(
    const FieldTemplate &field, const nlohmann::json &value, Byte *component_data,
    std::string &error
);
nlohmann::json ComponentToJson(const ComponentInstance &component, const TemplateRegistry &registry);
ComponentInstance ComponentFromJson(
    const std::string &template_name, const nlohmann::json &values,
    const TemplateRegistry &registry, std::vector<std::string> &warnings
);

nlohmann::json SerializeScene(const EditorScene &scene, const TemplateRegistry &registry);
std::optional<EditorScene> DeserializeScene(
    const nlohmann::json &json, const TemplateRegistry &registry,
    std::vector<std::string> &warnings, std::string &error
);

Bool SaveSceneFile(
    const EditorScene &scene, const TemplateRegistry &registry, const std::filesystem::path &path,
    std::string &error
);
std::optional<EditorScene> LoadSceneFile(
    const std::filesystem::path &path, const TemplateRegistry &registry,
    std::vector<std::string> &warnings, std::string &error
);
} // namespace editor
