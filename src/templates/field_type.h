#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
enum class FieldKind : UInt8
{
    BOOL,
    UINT8,
    UINT16,
    UINT32,
    UINT64,
    INT8,
    INT16,
    INT32,
    INT64,
    FLOAT,
    DOUBLE,
    CHAR,
    WCHAR,
    FVEC2,
    FVEC3,
    FVEC4,
    IVEC2,
    IVEC3,
    IVEC4,
    QUAT,
    MAT4,
    OPAQUE
};

struct FieldType
{
    std::string name;
    FieldKind kind{FieldKind::OPAQUE};
    FieldKind scalarKind{FieldKind::OPAQUE};
    UInt32 scalarCount{0};
    UInt32 size{0};
    UInt32 alignment{1};
    Bool isAlias{false};
};
} // namespace editor
