#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <optional>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
enum class FileBrowserMode : UInt8
{
    OPEN_FILE,
    SAVE_FILE,
    SELECT_FOLDER
};

struct FileBrowserState
{
    Bool requestOpen{false};
    FileBrowserMode mode{FileBrowserMode::OPEN_FILE};
    std::string title;
    std::string extension;
    std::filesystem::path directory;
    std::string fileName;
    std::string pathInput;
    std::string error;
};

void OpenFileBrowser(
    FileBrowserState &browser, const FileBrowserMode mode, const std::string &title,
    const std::filesystem::path &start_path, const std::string &extension
);
std::optional<std::filesystem::path> DrawFileBrowser(FileBrowserState &browser);
} // namespace editor
