#include "host_platform.h"

#include "compiled/warning_off.h"
#include <SDL3/SDL_video.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "compiled/warning_on.h"

#ifdef __EMSCRIPTEN__
// clang-format off
EM_JS(void, editor_host_flush_storage, (), {
    if (Module.editorSyncStorage) {
        Module.editorSyncStorage();
    }
});

EM_JS(void, editor_host_upload_files, (const char *directory_ptr), {
    const directory = UTF8ToString(directory_ptr);
    const input = document.createElement('input');
    input.type = 'file';
    input.multiple = true;
    input.onchange = async () => {
        for (const file of input.files) {
            const data = new Uint8Array(await file.arrayBuffer());
            const target = (directory.endsWith('/') ? directory : directory + '/') + file.name;
            try {
                FS.mkdirTree(directory);
                FS.writeFile(target, data);
                console.log('Uploaded ' + target);
            } catch (error) {
                console.error('Upload of ' + file.name + ' failed', error);
            }
        }
        if (Module.editorSyncStorage) {
            Module.editorSyncStorage();
        }
    };
    input.click();
});

EM_JS(void, editor_host_download_file, (const char *path_ptr), {
    const path = UTF8ToString(path_ptr);
    try {
        const data = FS.readFile(path);
        const blob = new Blob([data], {type: 'application/octet-stream'});
        const link = document.createElement('a');
        link.href = URL.createObjectURL(blob);
        link.download = path.split('/').pop();
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(link.href), 1000);
    } catch (error) {
        console.error('Download of ' + path + ' failed', error);
    }
});
// clang-format on
#endif

namespace editor::host
{
std::filesystem::path GetWorkDirectory()
{
    if constexpr (IsWeb())
    {
        return WEB_WORK_DIRECTORY;
    }
    std::error_code error_code;
    return std::filesystem::current_path(error_code);
}

std::filesystem::path GetDefaultSettingsPath()
{
    if constexpr (IsWeb())
    {
        return std::filesystem::path(WEB_WORK_DIRECTORY) / "evogine_editor.json";
    }
    return "evogine_editor.json";
}

const Char *GetLayoutIniPath()
{
#ifdef __EMSCRIPTEN__
    return "/projects/evogine_editor_layout.ini";
#else
    return "evogine_editor_layout.ini";
#endif
}

void OnWindowCreated(void *sdl_window)
{
#ifdef __EMSCRIPTEN__
    SDL_SetWindowFillDocument(static_cast<SDL_Window *>(sdl_window), true);
#else
    (void)sdl_window;
#endif
}

void FlushStorage()
{
#ifdef __EMSCRIPTEN__
    editor_host_flush_storage();
#endif
}

void UploadFiles(const std::filesystem::path &directory)
{
#ifdef __EMSCRIPTEN__
    editor_host_upload_files(directory.string().c_str());
#else
    (void)directory;
#endif
}

void DownloadFile(const std::filesystem::path &path)
{
#ifdef __EMSCRIPTEN__
    editor_host_download_file(path.string().c_str());
#else
    (void)path;
#endif
}
} // namespace editor::host
