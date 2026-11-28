#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <optional>
#include <string>
#include "compiled/warning_on.h"

// Differences between the native editor and the browser (Emscripten) build.
// In the browser the file system is virtual: user files live in WEB_WORK_DIRECTORY, which is
// backed by IndexedDB (mounted by shell.html) and synced periodically, and files move in and out
// of the browser through upload and download.
namespace editor::host
{
constexpr const Char *WEB_WORK_DIRECTORY = "/projects";

constexpr Bool IsWeb()
{
#ifdef __EMSCRIPTEN__
    return true;
#else
    return false;
#endif
}

// Native: the process working directory. Web: the persistent project directory.
std::filesystem::path GetWorkDirectory();
std::filesystem::path GetDefaultSettingsPath();
const Char *GetLayoutIniPath();

// Called once the window exists; on the web it makes the canvas fill the page.
void OnWindowCreated(void *sdl_window);

// Web only (no-ops natively): writes pending changes to IndexedDB, opens the browser file
// picker and copies the chosen files into `directory`, or offers `path` as a download.
void FlushStorage();
void UploadFiles(const std::filesystem::path &directory);
void DownloadFile(const std::filesystem::path &path);

// Web only: a folder from the user's computer, copied into /local/<name> (web/local_folder.js).
// When connected, files written there are saved back to disk and changes on disk are read in.
struct LocalFolder
{
    std::filesystem::path path;
    Bool connected{false};
    Int32 skippedFiles{0};
};

// Asks the browser for a folder; the result arrives later through TakeOpenedLocalFolder
void OpenLocalFolder();
// Name of the folder opened in an earlier session that can be reconnected, or empty
std::string GetReopenableLocalFolderName();
void ReopenLocalFolder();
std::optional<LocalFolder> TakeOpenedLocalFolder();
} // namespace editor::host
