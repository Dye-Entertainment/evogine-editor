#pragma once
#include "field_type.h"
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
struct FieldTemplate
{
    std::string name;
    std::string typeName;
    FieldType type;
    UInt32 arrayCount{1};
    std::string defaultValue;
    Bool hasEditorVisible{false};
    Bool editorVisible{true};
    UInt32 offset{0};
    UInt32 size{0};
    nlohmann::json source;
};

struct ComponentTemplate
{
    std::string name;
    std::filesystem::path sourcePath;
    std::filesystem::path sourceDirectory;
    Bool isEngineTemplate{false};
    std::vector<std::string> includes;
    std::vector<FieldTemplate> fields;
    UInt32 size{1};
    UInt32 alignment{1};
    Bool hasOpaqueFields{false};
    std::vector<Byte> defaultData;
    std::vector<std::string> warnings;
    std::vector<std::string> errors;
    nlohmann::json source;
};
} // namespace editor
