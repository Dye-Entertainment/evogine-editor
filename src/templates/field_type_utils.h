#pragma once
#include "field_type.h"

#include "compiled/warning_off.h"
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
const FieldType *FindFieldType(const std::string &type_name);
const std::vector<FieldType> &GetFieldTypes();
FieldType GetOpaqueFieldType(const std::string &type_name);
Bool IsIntegerKind(const FieldKind kind);
Bool IsSignedKind(const FieldKind kind);
Bool IsFloatingKind(const FieldKind kind);
Bool IsEntityReferenceType(const std::string &type_name);
} // namespace editor
