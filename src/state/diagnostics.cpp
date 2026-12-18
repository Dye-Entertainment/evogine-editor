#include "diagnostics.h"

#include "compiled/warning_off.h"
#include <regex>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
std::filesystem::path MakeAbsolute(const std::string &file, const std::filesystem::path &working_directory)
{
    const std::filesystem::path path(file);
    if (path.is_absolute() || working_directory.empty())
    {
        return path.lexically_normal();
    }
    return (working_directory / path).lexically_normal();
}

LogLevel LevelOf(const std::string &word)
{
    if (word.find("error") != std::string::npos || word == "ERROR")
    {
        return LogLevel::ERROR;
    }
    if (word.find("warning") != std::string::npos || word == "WARNING")
    {
        return LogLevel::WARNING;
    }
    return LogLevel::INFO;
}
} // namespace

Diagnostic ParseDiagnostic(const std::string &raw_line, const std::filesystem::path &working_directory)
{
    static const std::regex ANSI(R"(\x1B\[[0-9;]*[A-Za-z])");
    const std::string line = std::regex_replace(raw_line, ANSI, "");
    static const std::regex HAXE(R"(^(.+\.hx):(\d+): (?:characters|character|lines) [^:]*: (.*)$)");
    static const std::regex CLANG(R"(^(.+?):(\d+):(?:\d+:)? (fatal error|error|warning|note): (.*)$)");
    static const std::regex ENGINE(R"(^\[(INFO|WARNING|ERROR)\] ?(.*?)(?:\s+\[ (.+):(\d+) \])?\s*$)");
    Diagnostic diagnostic;
    diagnostic.message = line;
    std::smatch match;
    if (std::regex_match(line, match, HAXE))
    {
        const std::string message = match[3];
        diagnostic.level = message.rfind("Warning", 0) == 0 ? LogLevel::WARNING : LogLevel::ERROR;
        diagnostic.file = MakeAbsolute(match[1], working_directory);
        diagnostic.line = std::stoi(match[2]);
        diagnostic.message = diagnostic.file.filename().string() + ":" + match[2].str() + ": " + message;
        return diagnostic;
    }
    if (std::regex_match(line, match, CLANG))
    {
        diagnostic.level = match[3] == "note" ? LogLevel::INFO : LevelOf(match[3]);
        diagnostic.file = MakeAbsolute(match[1], working_directory);
        diagnostic.line = std::stoi(match[2]);
        diagnostic.message = diagnostic.file.filename().string() + ":" + match[2].str() + ": " + match[3].str() + ": " + match[4].str();
        return diagnostic;
    }
    if (std::regex_match(line, match, ENGINE))
    {
        diagnostic.level = LevelOf(match[1]);
        diagnostic.message = match[2];
        return diagnostic;
    }
    return diagnostic;
}
} // namespace editor
