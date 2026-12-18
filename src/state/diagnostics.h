#pragma once
#include "editor_state.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
// A line of tool or game output, read for the Log: its level and, for compiler messages, the file
// and line it points to
struct Diagnostic
{
    LogLevel level{LogLevel::INFO};
    std::string message;
    std::filesystem::path file;
    Int32 line{0};
};

// Haxe ("src/A.hx:12: characters 3-9 : msg"), clang/gcc ("a.cpp:12:5: error: msg") and evogine
// log lines ("[ERROR] msg  [ /path/file.cpp:42 ]"); relative paths are taken from working_directory
Diagnostic ParseDiagnostic(const std::string &line, const std::filesystem::path &working_directory);
} // namespace editor
