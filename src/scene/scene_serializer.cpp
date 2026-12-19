#include "scene_serializer.h"
#include "editor_scene_utils.h"
#include "templates/component_template_utils.h"
#include "templates/field_type_utils.h"
#include "templates/template_registry.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
UInt32 ScalarByteSize(const FieldType &type)
{
    return type.scalarCount == 0 ? 0 : type.size / type.scalarCount;
}

template <typename T> T ReadValue(const Byte *source)
{
    T value{};
    std::memcpy(&value, source, sizeof(T));
    return value;
}

template <typename T> void WriteValue(Byte *destination, const T value)
{
    std::memcpy(destination, &value, sizeof(T));
}

nlohmann::json ScalarToJson(const FieldKind kind, const Byte *source)
{
    switch (kind)
    {
    case FieldKind::BOOL:
        return ReadValue<Bool>(source);
    case FieldKind::UINT8:
        return ReadValue<UInt8>(source);
    case FieldKind::UINT16:
        return ReadValue<UInt16>(source);
    case FieldKind::UINT32:
        return ReadValue<UInt32>(source);
    case FieldKind::UINT64:
        return ReadValue<UInt64>(source);
    case FieldKind::INT8:
        return ReadValue<Int8>(source);
    case FieldKind::CHAR:
        return static_cast<Int32>(ReadValue<Char>(source));
    case FieldKind::INT16:
        return ReadValue<Int16>(source);
    case FieldKind::INT32:
        return ReadValue<Int32>(source);
    case FieldKind::INT64:
        return ReadValue<Int64>(source);
    case FieldKind::WCHAR:
        return static_cast<Int64>(ReadValue<WChar>(source));
    case FieldKind::FLOAT:
        return ReadValue<Float>(source);
    case FieldKind::DOUBLE:
        return ReadValue<Double>(source);
    default:
        return nullptr;
    }
}

Bool ScalarFromJson(const FieldKind kind, const nlohmann::json &value, Byte *destination)
{
    if (kind == FieldKind::BOOL)
    {
        if (value.is_boolean())
        {
            WriteValue<Bool>(destination, value.get<Bool>());
            return true;
        }
        if (value.is_number())
        {
            WriteValue<Bool>(destination, value.get<Double>() != 0.0);
            return true;
        }
        return false;
    }
    if (!value.is_number() && !value.is_boolean())
    {
        return false;
    }
    const Bool is_unsigned = value.is_number_unsigned();
    const Double as_double = value.is_boolean() ? (value.get<Bool>() ? 1.0 : 0.0) : value.get<Double>();
    const Int64 as_signed = value.is_number_integer() ? value.get<Int64>()
                                                      : static_cast<Int64>(std::clamp(as_double, -9.2e18, 9.2e18));
    const UInt64 as_unsigned = is_unsigned ? value.get<UInt64>()
                               : (!value.is_number_integer() && as_double > 0.0)
                                   ? static_cast<UInt64>(std::min(as_double, 1.8e19))
                                   : static_cast<UInt64>(as_signed);
    switch (kind)
    {
    case FieldKind::UINT8:
        WriteValue<UInt8>(destination, static_cast<UInt8>(as_unsigned));
        return true;
    case FieldKind::UINT16:
        WriteValue<UInt16>(destination, static_cast<UInt16>(as_unsigned));
        return true;
    case FieldKind::UINT32:
        WriteValue<UInt32>(destination, static_cast<UInt32>(as_unsigned));
        return true;
    case FieldKind::UINT64:
        WriteValue<UInt64>(destination, as_unsigned);
        return true;
    case FieldKind::INT8:
        WriteValue<Int8>(destination, static_cast<Int8>(as_signed));
        return true;
    case FieldKind::CHAR:
        WriteValue<Char>(destination, static_cast<Char>(as_signed));
        return true;
    case FieldKind::INT16:
        WriteValue<Int16>(destination, static_cast<Int16>(as_signed));
        return true;
    case FieldKind::INT32:
        WriteValue<Int32>(destination, static_cast<Int32>(as_signed));
        return true;
    case FieldKind::INT64:
        WriteValue<Int64>(destination, as_signed);
        return true;
    case FieldKind::WCHAR:
        WriteValue<WChar>(destination, static_cast<WChar>(as_signed));
        return true;
    case FieldKind::FLOAT:
        WriteValue<Float>(destination, static_cast<Float>(as_double));
        return true;
    case FieldKind::DOUBLE:
        WriteValue<Double>(destination, as_double);
        return true;
    default:
        return false;
    }
}

nlohmann::json ElementToJson(const FieldType &type, const Byte *source)
{
    if (type.scalarCount == 1)
    {
        return ScalarToJson(type.scalarKind, source);
    }
    nlohmann::json values = nlohmann::json::array();
    const UInt32 scalar_size = ScalarByteSize(type);
    for (UInt32 index = 0; index < type.scalarCount; ++index)
    {
        values.push_back(ScalarToJson(type.scalarKind, source + index * scalar_size));
    }
    return values;
}

Bool ElementFromJson(const FieldType &type, const nlohmann::json &value, Byte *destination)
{
    if (type.scalarCount == 1)
    {
        return ScalarFromJson(type.scalarKind, value, destination);
    }
    if (!value.is_array() || value.size() != type.scalarCount)
    {
        return false;
    }
    const UInt32 scalar_size = ScalarByteSize(type);
    for (UInt32 index = 0; index < type.scalarCount; ++index)
    {
        if (!ScalarFromJson(type.scalarKind, value[index], destination + index * scalar_size))
        {
            return false;
        }
    }
    return true;
}
} // namespace

nlohmann::json FieldToJson(const FieldTemplate &field, const Byte *component_data)
{
    const Byte *source = component_data + field.offset;
    if (field.type.kind == FieldKind::CHAR && field.arrayCount > 1)
    {
        const auto *text = reinterpret_cast<const Char *>(source);
        return std::string(text, strnlen(text, field.arrayCount));
    }
    if (field.arrayCount == 1)
    {
        return ElementToJson(field.type, source);
    }
    nlohmann::json values = nlohmann::json::array();
    for (UInt32 index = 0; index < field.arrayCount; ++index)
    {
        values.push_back(ElementToJson(field.type, source + index * field.type.size));
    }
    return values;
}

Bool FieldFromJson(
    const FieldTemplate &field, const nlohmann::json &value, Byte *component_data,
    std::string &error
)
{
    Byte *destination = component_data + field.offset;
    std::vector<Byte> scratch(destination, destination + field.size);

    Bool success = true;
    if (field.type.kind == FieldKind::CHAR && field.arrayCount > 1)
    {
        if (!value.is_string())
        {
            success = false;
        }
        else
        {
            const auto text = value.get<std::string>();
            std::memset(scratch.data(), 0, scratch.size());
            std::memcpy(scratch.data(), text.data(), std::min<size_t>(text.size(), field.arrayCount - 1));
        }
    }
    else if (field.arrayCount == 1)
    {
        success = ElementFromJson(field.type, value, scratch.data());
    }
    else if (!value.is_array() || value.size() != field.arrayCount)
    {
        success = false;
    }
    else
    {
        for (UInt32 index = 0; index < field.arrayCount && success; ++index)
        {
            success = ElementFromJson(field.type, value[index], scratch.data() + index * field.type.size);
        }
    }

    if (!success)
    {
        error = "value " + value.dump() + " does not fit " + field.typeName +
                (field.arrayCount > 1 ? "[" + std::to_string(field.arrayCount) + "]" : "");
        return false;
    }
    std::memcpy(destination, scratch.data(), scratch.size());
    return true;
}

nlohmann::json ComponentToJson(const ComponentInstance &component, const TemplateRegistry &registry)
{
    nlohmann::json values = component.orphanedValues.is_object() ? component.orphanedValues
                                                                 : nlohmann::json::object();
    const auto *component_template = registry.Find(component.templateName);
    if (!component_template || component.templateMissing ||
        component.data.size() != component_template->size)
    {
        return values;
    }
    for (const auto &field : component_template->fields)
    {
        if (field.type.kind == FieldKind::OPAQUE || component.orphanedValues.contains(field.name))
        {
            continue;
        }
        // Runtime-only fields stay out of the file while they hold their default
        const Bool is_hidden = field.hasEditorVisible && !field.editorVisible;
        if (is_hidden && component_template->defaultData.size() >= field.offset + field.size &&
            std::memcmp(component.data.data() + field.offset,
                        component_template->defaultData.data() + field.offset, field.size) == 0)
        {
            continue;
        }
        values[field.name] = FieldToJson(field, component.data.data());
    }
    return values;
}

ComponentInstance ComponentFromJson(
    const std::string &template_name, const nlohmann::json &values,
    const TemplateRegistry &registry, std::vector<std::string> &warnings
)
{
    ComponentInstance component;
    component.templateName = template_name;

    const auto *component_template = registry.Find(template_name);
    if (!component_template)
    {
        component.templateMissing = true;
        component.orphanedValues = values.is_object() ? values : nlohmann::json::object();
        warnings.push_back("no template named '" + template_name + "', values are preserved as-is");
        return component;
    }

    component.data = component_template->defaultData;
    if (!values.is_object())
    {
        return component;
    }
    for (const auto &[key, value] : values.items())
    {
        const auto *field = FindField(*component_template, key);
        if (!field || field->type.kind == FieldKind::OPAQUE)
        {
            component.orphanedValues[key] = value;
            continue;
        }
        std::string error;
        if (!FieldFromJson(*field, value, component.data.data(), error))
        {
            component.orphanedValues[key] = value;
            warnings.push_back(template_name + "." + key + ": " + error + ", kept as orphaned value");
        }
    }
    return component;
}

nlohmann::json SerializeScene(const EditorScene &scene, const TemplateRegistry &registry)
{
    nlohmann::json entities = nlohmann::json::array();
    for (const auto id : CollectPreOrder(scene))
    {
        const auto &entity = scene.entities.at(id);
        nlohmann::json components = nlohmann::json::object();
        for (const auto &component : entity.components)
        {
            components[component.templateName] = ComponentToJson(component, registry);
        }
        entities.push_back({
            {"id", entity.id},
            {"name", entity.name},
            {"parent", entity.parent},
            {"components", components},
        });
    }
    nlohmann::json json = {
        {"format", SCENE_FORMAT_NAME},
        {"version", SCENE_FORMAT_VERSION},
    };
    if (!scene.systems.empty())
    {
        json["systems"] = scene.systems;
    }
    json["entities"] = entities;
    return json;
}

std::optional<EditorScene> DeserializeScene(
    const nlohmann::json &json, const TemplateRegistry &registry,
    std::vector<std::string> &warnings, std::string &error
)
{
    if (!json.is_object() || !json.contains("entities") || !json["entities"].is_array())
    {
        error = "scene file has no 'entities' array";
        return std::nullopt;
    }
    if (json.value("format", std::string{}) != SCENE_FORMAT_NAME)
    {
        warnings.push_back("scene 'format' is not '" + std::string(SCENE_FORMAT_NAME) + "'");
    }
    if (json.value("version", 0) > SCENE_FORMAT_VERSION)
    {
        warnings.push_back("scene was written by a newer editor version");
    }

    EditorScene scene;
    if (const auto systems = json.find("systems"); systems != json.end())
    {
        if (!systems->is_array())
        {
            warnings.push_back("scene 'systems' is not an array, ignored");
        }
        else
        {
            for (const auto &system : *systems)
            {
                if (system.is_string() && !system.get<std::string>().empty())
                {
                    scene.systems.push_back(system.get<std::string>());
                }
                else
                {
                    warnings.push_back("skipped a scene system that is not a name");
                }
            }
        }
    }
    std::vector<std::pair<EntityId, EntityId>> parent_links;
    for (const auto &entity_json : json["entities"])
    {
        if (!entity_json.is_object() || !entity_json.contains("id") ||
            !entity_json["id"].is_number_integer() || entity_json["id"].get<Int64>() <= 0)
        {
            warnings.push_back("skipped an entity without a valid 'id'");
            continue;
        }
        EditorEntity entity;
        entity.id = entity_json["id"].get<EntityId>();
        if (entity.id == NO_ENTITY || scene.entities.count(entity.id))
        {
            warnings.push_back("skipped entity with duplicate or reserved id " + std::to_string(entity.id));
            continue;
        }
        entity.name = entity_json.value("name", std::string("Entity"));
        const auto &parent_json = entity_json.contains("parent") ? entity_json["parent"] : nlohmann::json();
        const EntityId parent = parent_json.is_number_integer() && parent_json.get<Int64>() > 0 ? parent_json.get<EntityId>() : NO_ENTITY;
        if (entity_json.contains("components") && entity_json["components"].is_object())
        {
            for (const auto &[template_name, values] : entity_json["components"].items())
            {
                entity.components.push_back(
                    ComponentFromJson(template_name, values, registry, warnings)
                );
            }
            // Files keep components by name; show the Transform first, as when it was added
            std::stable_partition(
                entity.components.begin(), entity.components.end(),
                [](const ComponentInstance &component) { return component.templateName == "Transform"; }
            );
        }
        scene.nextId = std::max(scene.nextId, entity.id + 1);
        parent_links.emplace_back(entity.id, parent);
        scene.entities[entity.id] = std::move(entity);
    }

    for (const auto &[id, parent] : parent_links)
    {
        auto &entity = scene.entities[id];
        if (parent != NO_ENTITY && (!scene.entities.count(parent) || parent == id))
        {
            warnings.push_back("entity " + std::to_string(id) + " has unknown parent, moved to root");
            entity.parent = NO_ENTITY;
        }
        else
        {
            entity.parent = parent;
        }
    }
    for (const auto &[id, parent] : parent_links)
    {
        auto &entity = scene.entities[id];
        if (entity.parent != NO_ENTITY && IsAncestor(scene, id, id))
        {
            warnings.push_back("entity " + std::to_string(id) + " is part of a parent cycle, moved to root");
            entity.parent = NO_ENTITY;
        }
        GetSiblingList(scene, entity.parent).push_back(id);
    }
    return scene;
}

Bool SaveSceneFile(
    const EditorScene &scene, const TemplateRegistry &registry, const std::filesystem::path &path,
    std::string &error
)
{
    std::error_code error_code;
    if (path.has_parent_path())
    {
        std::filesystem::create_directories(path.parent_path(), error_code);
    }
    const auto temporary_path = path.string() + ".tmp";
    {
        std::ofstream stream(temporary_path, std::ios::trunc);
        if (!stream.is_open())
        {
            error = "cannot write " + path.string();
            return false;
        }
        stream << SerializeScene(scene, registry).dump(2) << '\n';
        if (!stream.good())
        {
            error = "failed while writing " + path.string();
            return false;
        }
    }
    std::filesystem::rename(temporary_path, path, error_code);
    if (error_code)
    {
        error = "cannot replace " + path.string() + ": " + error_code.message();
        return false;
    }
    return true;
}

std::optional<EditorScene> LoadSceneFile(
    const std::filesystem::path &path, const TemplateRegistry &registry,
    std::vector<std::string> &warnings, std::string &error
)
{
    std::ifstream stream(path);
    if (!stream.is_open())
    {
        error = "cannot open " + path.string();
        return std::nullopt;
    }
    nlohmann::json json;
    try
    {
        stream >> json;
    }
    catch (const nlohmann::json::parse_error &exception)
    {
        error = exception.what();
        return std::nullopt;
    }
    return DeserializeScene(json, registry, warnings, error);
}
} // namespace editor
