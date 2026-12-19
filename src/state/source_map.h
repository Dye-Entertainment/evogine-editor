#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <optional>
#include "compiled/warning_on.h"

namespace editor
{
struct SourceLocation
{
    std::filesystem::path file;
    // 1-based
    Int32 line{0};
};

// Where a position in a generated script (1-based line and column) came from, through the
// source map next to it (<script>.map, source map version 3, as Haxe writes with -D source-map).
// Maps are cached and read again when they change on disk.
std::optional<SourceLocation> MapScriptLocation(const std::filesystem::path &script, const Int32 line, const Int32 column);
} // namespace editor
