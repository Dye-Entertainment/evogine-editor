#include "field_type_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
FieldType MakeScalar(const std::string &name, const FieldKind kind, const UInt32 size)
{
    return FieldType{name, kind, kind, 1, size, size, false};
}

FieldType MakeVector(
    const std::string &name, const FieldKind kind, const FieldKind scalar_kind,
    const UInt32 scalar_count
)
{
    return FieldType{name, kind, scalar_kind, scalar_count, scalar_count * 4, 4, false};
}

FieldType MakeAlias(FieldType type, const std::string &alias)
{
    type.name = alias;
    type.isAlias = true;
    return type;
}

std::vector<FieldType> BuildFieldTypes()
{
    std::vector<FieldType> types = {
        MakeScalar("Bool", FieldKind::BOOL, sizeof(Bool)),
        MakeScalar("UInt8", FieldKind::UINT8, sizeof(UInt8)),
        MakeScalar("UInt16", FieldKind::UINT16, sizeof(UInt16)),
        MakeScalar("UInt32", FieldKind::UINT32, sizeof(UInt32)),
        MakeScalar("UInt64", FieldKind::UINT64, sizeof(UInt64)),
        MakeScalar("Int8", FieldKind::INT8, sizeof(Int8)),
        MakeScalar("Int16", FieldKind::INT16, sizeof(Int16)),
        MakeScalar("Int32", FieldKind::INT32, sizeof(Int32)),
        MakeScalar("Int64", FieldKind::INT64, sizeof(Int64)),
        MakeScalar("Float", FieldKind::FLOAT, sizeof(Float)),
        MakeScalar("Double", FieldKind::DOUBLE, sizeof(Double)),
        MakeScalar("Char", FieldKind::CHAR, sizeof(Char)),
        MakeScalar("WChar", FieldKind::WCHAR, sizeof(WChar)),
        MakeVector("FVec2", FieldKind::FVEC2, FieldKind::FLOAT, 2),
        MakeVector("FVec3", FieldKind::FVEC3, FieldKind::FLOAT, 3),
        MakeVector("FVec4", FieldKind::FVEC4, FieldKind::FLOAT, 4),
        MakeVector("IVec2", FieldKind::IVEC2, FieldKind::INT32, 2),
        MakeVector("IVec3", FieldKind::IVEC3, FieldKind::INT32, 3),
        MakeVector("IVec4", FieldKind::IVEC4, FieldKind::INT32, 4),
        MakeVector("Quat", FieldKind::QUAT, FieldKind::FLOAT, 4),
        MakeVector("Mat4", FieldKind::MAT4, FieldKind::FLOAT, 16),
    };

    const auto find = [&types](const std::string &name)
    {
        return *std::find_if(
            types.begin(), types.end(), [&name](const FieldType &type) { return type.name == name; }
        );
    };

    const std::vector<std::pair<std::string, std::string>> aliases = {
        {"bool", "Bool"},
        {"float", "Float"},
        {"double", "Double"},
        {"char", "Char"},
        {"int", "Int32"},
        {"uint8_t", "UInt8"},
        {"uint16_t", "UInt16"},
        {"uint32_t", "UInt32"},
        {"uint64_t", "UInt64"},
        {"int8_t", "Int8"},
        {"int16_t", "Int16"},
        {"int32_t", "Int32"},
        {"int64_t", "Int64"},
        {"Byte", "UInt8"},
        {"ecs::EntityID", "UInt64"},
        {"EntityID", "UInt64"},
        {"ecs::ComponentID", "UInt64"},
    };

    for (const auto &[alias, target] : aliases)
    {
        types.push_back(MakeAlias(find(target), alias));
    }
    return types;
}
} // namespace

const std::vector<FieldType> &GetFieldTypes()
{
    static const std::vector<FieldType> types = BuildFieldTypes();
    return types;
}

const FieldType *FindFieldType(const std::string &type_name)
{
    const auto &types = GetFieldTypes();
    const auto it = std::find_if(
        types.begin(), types.end(),
        [&type_name](const FieldType &type) { return type.name == type_name; }
    );
    return it == types.end() ? nullptr : &*it;
}

FieldType GetOpaqueFieldType(const std::string &type_name)
{
    return FieldType{type_name, FieldKind::OPAQUE, FieldKind::OPAQUE, 0, 0, 1, false};
}

Bool IsIntegerKind(const FieldKind kind)
{
    switch (kind)
    {
    case FieldKind::UINT8:
    case FieldKind::UINT16:
    case FieldKind::UINT32:
    case FieldKind::UINT64:
    case FieldKind::INT8:
    case FieldKind::INT16:
    case FieldKind::INT32:
    case FieldKind::INT64:
    case FieldKind::CHAR:
    case FieldKind::WCHAR:
        return true;
    default:
        return false;
    }
}

Bool IsSignedKind(const FieldKind kind)
{
    switch (kind)
    {
    case FieldKind::INT8:
    case FieldKind::INT16:
    case FieldKind::INT32:
    case FieldKind::INT64:
    case FieldKind::CHAR:
    case FieldKind::WCHAR:
        return true;
    default:
        return false;
    }
}

Bool IsFloatingKind(const FieldKind kind)
{
    return kind == FieldKind::FLOAT || kind == FieldKind::DOUBLE;
}

Bool IsEntityReferenceType(const std::string &type_name)
{
    return type_name == "ecs::EntityID" || type_name == "EntityID";
}
} // namespace editor
