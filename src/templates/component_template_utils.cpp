#include "component_template_utils.h"
#include "field_type_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
UInt32 AlignUp(const UInt32 value, const UInt32 alignment)
{
    return alignment <= 1 ? value : (value + alignment - 1) / alignment * alignment;
}

std::string Trim(const std::string &text)
{
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
    {
        return {};
    }
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

std::vector<std::string> SplitDefaultTokens(const std::string &text)
{
    std::vector<std::string> tokens;
    std::string current;
    Bool in_quotes = false;
    Char quote = 0;
    for (const Char character : text)
    {
        if (in_quotes)
        {
            current += character;
            if (character == quote)
            {
                in_quotes = false;
            }
            continue;
        }
        if (character == '"' || character == '\'')
        {
            in_quotes = true;
            quote = character;
            current += character;
            continue;
        }
        if (character == ',')
        {
            tokens.push_back(Trim(current));
            current.clear();
            continue;
        }
        current += character;
    }
    if (!Trim(current).empty() || !tokens.empty())
    {
        tokens.push_back(Trim(current));
    }
    return tokens;
}

std::optional<long double> ParseNumberToken(std::string token)
{
    token = Trim(token);
    if (token.empty())
    {
        return std::nullopt;
    }
    if (token == "true")
    {
        return 1.0L;
    }
    if (token == "false" || token == "nullptr")
    {
        return 0.0L;
    }
    if (token == "INVALID_ENTITY_ID" || token == "ecs::INVALID_ENTITY_ID")
    {
        return static_cast<long double>(std::numeric_limits<UInt64>::max());
    }
    if (token.size() >= 3 && token.front() == '\'' && token.back() == '\'')
    {
        return static_cast<long double>(static_cast<unsigned char>(token[1]));
    }
    while (!token.empty() && std::strchr("fFuUlL", token.back()) != nullptr &&
           !(token.size() > 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X') &&
             std::isxdigit(static_cast<unsigned char>(token.back()))))
    {
        token.pop_back();
    }
    try
    {
        size_t consumed = 0;
        if (token.find_first_of(".eE") != std::string::npos &&
            token.find("0x") == std::string::npos)
        {
            const long double value = std::stold(token, &consumed);
            return consumed == token.size() ? std::optional<long double>(value) : std::nullopt;
        }
        if (!token.empty() && token[0] == '-')
        {
            const long long value = std::stoll(token, &consumed, 0);
            return consumed == token.size() ? std::optional<long double>(value) : std::nullopt;
        }
        const unsigned long long value = std::stoull(token, &consumed, 0);
        return consumed == token.size() ? std::optional<long double>(value) : std::nullopt;
    }
    catch (...)
    {
        return std::nullopt;
    }
}

void WriteScalar(const FieldKind kind, const long double value, Byte *destination)
{
    switch (kind)
    {
    case FieldKind::BOOL:
    {
        const Bool typed = value != 0.0L;
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::UINT8:
    {
        const auto typed = static_cast<UInt8>(static_cast<unsigned long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::UINT16:
    {
        const auto typed = static_cast<UInt16>(static_cast<unsigned long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::UINT32:
    {
        const auto typed = static_cast<UInt32>(static_cast<unsigned long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::UINT64:
    {
        const auto typed = value >= static_cast<long double>(std::numeric_limits<UInt64>::max())
                               ? std::numeric_limits<UInt64>::max()
                               : static_cast<UInt64>(value);
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::INT8:
    case FieldKind::CHAR:
    {
        const auto typed = static_cast<Int8>(static_cast<long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::INT16:
    {
        const auto typed = static_cast<Int16>(static_cast<long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::INT32:
    {
        const auto typed = static_cast<Int32>(static_cast<long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::INT64:
    {
        const auto typed = static_cast<Int64>(value);
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::WCHAR:
    {
        const auto typed = static_cast<WChar>(static_cast<long long>(value));
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::FLOAT:
    {
        const auto typed = static_cast<Float>(value);
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    case FieldKind::DOUBLE:
    {
        const auto typed = static_cast<Double>(value);
        std::memcpy(destination, &typed, sizeof(typed));
        break;
    }
    default:
        break;
    }
}

UInt32 ScalarSize(const FieldKind kind)
{
    switch (kind)
    {
    case FieldKind::BOOL:
    case FieldKind::UINT8:
    case FieldKind::INT8:
    case FieldKind::CHAR:
        return 1;
    case FieldKind::UINT16:
    case FieldKind::INT16:
        return 2;
    case FieldKind::UINT64:
    case FieldKind::INT64:
    case FieldKind::DOUBLE:
        return 8;
    case FieldKind::WCHAR:
        return sizeof(WChar);
    default:
        return 4;
    }
}

std::string StringValueOrEmpty(const nlohmann::json &json, const char *key)
{
    if (!json.contains(key))
    {
        return {};
    }
    const auto &value = json[key];
    if (value.is_string())
    {
        return value.get<std::string>();
    }
    if (value.is_boolean())
    {
        return value.get<Bool>() ? "true" : "false";
    }
    if (value.is_number())
    {
        return value.dump();
    }
    return {};
}
} // namespace

std::string GetRequiredInclude(const std::string &type_name)
{
    const FieldType *type = FindFieldType(type_name);
    if (!type)
    {
        return {};
    }
    if (IsEntityReferenceType(type_name))
    {
        return "ecs/core/types.h";
    }
    switch (type->kind)
    {
    case FieldKind::FVEC2:
        return "primitive/fvec2.h";
    case FieldKind::FVEC3:
        return "primitive/fvec3.h";
    case FieldKind::FVEC4:
        return "primitive/fvec4.h";
    case FieldKind::IVEC2:
        return "primitive/ivec2.h";
    case FieldKind::IVEC3:
        return "primitive/ivec3.h";
    case FieldKind::IVEC4:
        return "primitive/ivec4.h";
    case FieldKind::QUAT:
        return "primitive/quat.h";
    case FieldKind::MAT4:
        return "primitive/mat4.h";
    case FieldKind::OPAQUE:
        return {};
    default:
        return type->isAlias && type_name.find("::") == std::string::npos && std::islower(static_cast<unsigned char>(type_name[0]))
                   ? std::string{}
                   : "platform/types.h";
    }
}

std::vector<std::string> GetMissingIncludes(const ComponentTemplate &component_template)
{
    std::vector<std::string> missing;
    for (const auto &field : component_template.fields)
    {
        const std::string include = GetRequiredInclude(field.typeName);
        if (include.empty() ||
            std::find(component_template.includes.begin(), component_template.includes.end(), include) != component_template.includes.end() ||
            std::find(missing.begin(), missing.end(), include) != missing.end())
        {
            continue;
        }
        missing.push_back(include);
    }
    return missing;
}

const FieldTemplate *FindField(const ComponentTemplate &component_template, const std::string &name)
{
    const auto it = std::find_if(
        component_template.fields.begin(), component_template.fields.end(),
        [&name](const FieldTemplate &field) { return field.name == name; }
    );
    return it == component_template.fields.end() ? nullptr : &*it;
}

std::string SnakeToPascal(const std::string &snake)
{
    std::string result;
    std::stringstream stream(snake);
    std::string part;
    while (std::getline(stream, part, '_'))
    {
        if (part.empty())
        {
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(part[0])))
        {
            std::transform(part.begin(), part.end(), part.begin(), ::toupper);
            result += part;
            continue;
        }
        part[0] = static_cast<Char>(std::toupper(static_cast<unsigned char>(part[0])));
        result += part;
    }
    return result;
}

std::string PascalToSnake(const std::string &pascal)
{
    std::string result;
    for (size_t index = 0; index < pascal.size(); ++index)
    {
        const auto character = static_cast<unsigned char>(pascal[index]);
        if (index > 0)
        {
            const auto previous = static_cast<unsigned char>(pascal[index - 1]);
            const Bool next_is_lower =
                index + 1 < pascal.size() &&
                std::islower(static_cast<unsigned char>(pascal[index + 1]));
            const Bool boundary =
                (std::isupper(character) && std::islower(previous)) ||
                (std::isdigit(character) && !std::isdigit(previous) && previous != '_') ||
                (std::isupper(character) && std::isupper(previous) && next_is_lower);
            if (boundary && result.back() != '_')
            {
                result += '_';
            }
        }
        result += static_cast<Char>(std::tolower(character));
    }
    return result;
}

Bool IsValidIdentifier(const std::string &text)
{
    if (text.empty() || std::isdigit(static_cast<unsigned char>(text[0])))
    {
        return false;
    }
    return std::all_of(
        text.begin(), text.end(),
        [](const Char character)
        { return std::isalnum(static_cast<unsigned char>(character)) || character == '_'; }
    );
}

Bool WriteFieldDefault(const FieldTemplate &field, Byte *destination, std::string &error)
{
    const auto &type = field.type;
    if (type.kind == FieldKind::OPAQUE)
    {
        return true;
    }
    std::memset(destination, 0, field.size);

    const std::string trimmed = Trim(field.defaultValue);
    if (trimmed.empty())
    {
        return true;
    }

    if (type.kind == FieldKind::CHAR && field.arrayCount > 1 && trimmed.size() >= 2 &&
        trimmed.front() == '"' && trimmed.back() == '"')
    {
        const std::string text = trimmed.substr(1, trimmed.size() - 2);
        std::memcpy(destination, text.data(), std::min<size_t>(text.size(), field.arrayCount - 1));
        return true;
    }

    const auto tokens = SplitDefaultTokens(trimmed);
    const UInt32 scalar_size = ScalarSize(type.scalarKind);
    const UInt32 max_scalars = type.scalarCount * field.arrayCount;
    if (tokens.size() > max_scalars)
    {
        error = "default '" + field.defaultValue + "' has " + std::to_string(tokens.size()) +
                " values but " + field.typeName + " holds " + std::to_string(max_scalars);
        return false;
    }

    for (size_t index = 0; index < tokens.size(); ++index)
    {
        const auto value = ParseNumberToken(tokens[index]);
        if (!value.has_value())
        {
            error = "cannot parse default value '" + tokens[index] + "' for " + field.typeName;
            return false;
        }
        WriteScalar(type.scalarKind, *value, destination + index * scalar_size);
    }
    return true;
}

void FinalizeComponentTemplate(ComponentTemplate &component_template)
{
    component_template.warnings.clear();
    component_template.errors.clear();
    component_template.hasOpaqueFields = false;

    std::sort(
        component_template.fields.begin(), component_template.fields.end(),
        [](const FieldTemplate &left, const FieldTemplate &right) { return left.name < right.name; }
    );

    if (!IsValidIdentifier(component_template.name))
    {
        component_template.errors.push_back(
            "component name '" + component_template.name + "' is not a valid C++ identifier"
        );
    }

    std::set<std::string> seen;
    UInt32 offset = 0;
    UInt32 alignment = 1;
    for (auto &field : component_template.fields)
    {
        if (!seen.insert(field.name).second)
        {
            component_template.errors.push_back("duplicate property '" + field.name + "'");
        }
        if (!IsValidIdentifier(field.name))
        {
            component_template.errors.push_back(
                "property '" + field.name + "' is not a valid C++ identifier"
            );
        }
        if (field.arrayCount == 0)
        {
            component_template.errors.push_back(
                "property '" + field.name + "' has array_count 0"
            );
            field.arrayCount = 1;
        }

        const FieldType *known_type = FindFieldType(field.typeName);
        field.type = known_type ? *known_type : GetOpaqueFieldType(field.typeName);
        if (field.type.kind == FieldKind::OPAQUE)
        {
            component_template.hasOpaqueFields = true;
            component_template.warnings.push_back(
                "property '" + field.name + "' uses type '" + field.typeName +
                "' which is managed at runtime only (not editable or serialized)"
            );
            field.offset = 0;
            field.size = 0;
            continue;
        }

        field.size = field.type.size * field.arrayCount;
        offset = AlignUp(offset, field.type.alignment);
        field.offset = offset;
        offset += field.size;
        alignment = std::max(alignment, field.type.alignment);
    }

    component_template.alignment = alignment;
    component_template.size = std::max<UInt32>(1, AlignUp(offset, alignment));
    component_template.defaultData.assign(component_template.size, 0);

    for (const auto &field : component_template.fields)
    {
        std::string error;
        if (field.type.kind != FieldKind::OPAQUE &&
            !WriteFieldDefault(field, component_template.defaultData.data() + field.offset, error))
        {
            component_template.errors.push_back("property '" + field.name + "': " + error);
        }
    }

    if (!component_template.sourcePath.empty())
    {
        const std::string stem = component_template.sourcePath.stem().string();
        const std::string expected = SnakeToPascal(stem);
        if (expected != component_template.name)
        {
            component_template.warnings.push_back(
                "file name '" + stem + ".json' maps to ecs::components::" + expected +
                " in GENERATE_ECS_HEADER but the template declares '" + component_template.name +
                "'"
            );
        }
    }

    if (component_template.hasOpaqueFields)
    {
        component_template.warnings.push_back(
            "layout excludes runtime-only properties, so offsets will not match the compiled struct"
        );
    }
}

std::optional<ComponentTemplate> ParseComponentTemplate(
    const nlohmann::json &json, const std::filesystem::path &source_path, std::string &error
)
{
    if (!json.is_object())
    {
        error = "template root must be a JSON object";
        return std::nullopt;
    }
    if (!json.contains("name") || !json["name"].is_string())
    {
        error = "template is missing a string 'name'";
        return std::nullopt;
    }

    ComponentTemplate component_template;
    component_template.name = json["name"].get<std::string>();
    component_template.sourcePath = source_path;
    component_template.sourceDirectory = source_path.parent_path();
    component_template.source = json;

    if (json.contains("properties"))
    {
        if (!json["properties"].is_object())
        {
            error = "'properties' must be an object";
            return std::nullopt;
        }
        for (const auto &[property_name, property] : json["properties"].items())
        {
            if (!property.is_object() || !property.contains("type") ||
                !property["type"].is_string())
            {
                error = "property '" + property_name + "' is missing a string 'type'";
                return std::nullopt;
            }
            FieldTemplate field;
            field.name = property_name;
            field.typeName = Trim(property["type"].get<std::string>());
            field.source = property;
            if (property.contains("array_count"))
            {
                const auto &count = property["array_count"];
                if (count.is_number_integer() && count.get<long long>() > 0)
                {
                    field.arrayCount = count.get<UInt32>();
                }
                else if (count.is_string())
                {
                    const auto parsed = ParseNumberToken(count.get<std::string>());
                    field.arrayCount = parsed ? static_cast<UInt32>(*parsed) : 0;
                }
                else
                {
                    field.arrayCount = 0;
                }
            }
            field.defaultValue = StringValueOrEmpty(property, "default");
            if (property.contains("editorvisible"))
            {
                field.hasEditorVisible = true;
                const std::string visible = StringValueOrEmpty(property, "editorvisible");
                field.editorVisible = visible != "false" && visible != "0";
            }
            component_template.fields.push_back(field);
        }
    }

    if (json.contains("includes") && json["includes"].is_array())
    {
        for (const auto &include : json["includes"])
        {
            if (include.is_string())
            {
                component_template.includes.push_back(include.get<std::string>());
            }
        }
    }

    FinalizeComponentTemplate(component_template);
    return component_template;
}

std::optional<ComponentTemplate>
LoadComponentTemplate(const std::filesystem::path &path, std::string &error)
{
    std::ifstream stream(path);
    if (!stream.is_open())
    {
        error = "cannot open file";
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
    return ParseComponentTemplate(json, path, error);
}

nlohmann::json ComponentTemplateToJson(const ComponentTemplate &component_template)
{
    nlohmann::json json = component_template.source.is_object() ? component_template.source
                                                                : nlohmann::json::object();
    json["name"] = component_template.name;

    nlohmann::json properties = nlohmann::json::object();
    for (const auto &field : component_template.fields)
    {
        nlohmann::json property =
            field.source.is_object() ? field.source : nlohmann::json::object();
        property["type"] = field.typeName;
        if (field.arrayCount > 1)
        {
            property["array_count"] = field.arrayCount;
        }
        else
        {
            property.erase("array_count");
        }
        if (!field.defaultValue.empty())
        {
            property["default"] = field.defaultValue;
        }
        else
        {
            property.erase("default");
        }
        if (field.hasEditorVisible)
        {
            property["editorvisible"] = field.editorVisible ? "true" : "false";
        }
        else
        {
            property.erase("editorvisible");
        }
        properties[field.name] = property;
    }
    json["properties"] = properties;

    if (!component_template.includes.empty())
    {
        json["includes"] = component_template.includes;
    }
    else
    {
        json.erase("includes");
    }
    return json;
}

Bool SaveComponentTemplate(
    const ComponentTemplate &component_template, const std::filesystem::path &path,
    std::string &error
)
{
    std::error_code error_code;
    std::filesystem::create_directories(path.parent_path(), error_code);
    std::ofstream stream(path, std::ios::trunc);
    if (!stream.is_open())
    {
        error = "cannot write " + path.string();
        return false;
    }
    stream << ComponentTemplateToJson(component_template).dump(2) << '\n';
    return stream.good();
}

std::string GenerateStructPreview(const ComponentTemplate &component_template)
{
    std::ostringstream stream;
    for (const auto &include : component_template.includes)
    {
        stream << "#include \"" << include << "\"\n";
    }
    if (!component_template.includes.empty())
    {
        stream << '\n';
    }
    stream << "namespace ecs::components\n{\nstruct " << component_template.name << "\n{\n";
    for (const auto &field : component_template.fields)
    {
        stream << "    " << field.typeName << ' ' << field.name;
        if (field.arrayCount > 1)
        {
            stream << '[' << field.arrayCount << ']';
        }
        stream << '{' << field.defaultValue << "};";
        if (field.type.kind != FieldKind::OPAQUE)
        {
            stream << " // offset " << field.offset << ", size " << field.size;
        }
        stream << '\n';
    }
    stream << "}; // size " << component_template.size << ", align "
           << component_template.alignment << "\n}\n";
    return stream.str();
}
} // namespace editor
