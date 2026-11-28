#include "host_platform.h"

#include "compiled/warning_off.h"
#include <SDL3/SDL_video.h>
#include <cstdlib>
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
EM_JS_DEPS(editor_host_local_folder, "$stringToNewUTF8");

EM_JS(void, editor_host_open_local_folder, (), {
    if (Module.editorOpenLocalFolder) {
        Module.editorOpenLocalFolder();
    }
});

EM_JS(void, editor_host_reopen_local_folder, (), {
    if (Module.editorReopenLocalFolder) {
        Module.editorReopenLocalFolder();
    }
});

EM_JS(char *, editor_host_reopenable_local_folder, (), {
    const name = Module.editorStoredLocalFolderName ? Module.editorStoredLocalFolderName() : '';
    return name ? stringToNewUTF8(name) : 0;
});

EM_JS(char *, editor_host_take_opened_local_folder, (int *connected, int *skipped), {
    const ready = Module.editorTakeOpenedLocalFolder ? Module.editorTakeOpenedLocalFolder() : null;
    if (!ready) {
        return 0;
    }
    HEAP32[connected >> 2] = ready.writable ? 1 : 0;
    HEAP32[skipped >> 2] = ready.skipped | 0;
    return stringToNewUTF8(ready.path);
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

void OpenLocalFolder()
{
#ifdef __EMSCRIPTEN__
    editor_host_open_local_folder();
#endif
}

std::string GetReopenableLocalFolderName()
{
#ifdef __EMSCRIPTEN__
    char *name = editor_host_reopenable_local_folder();
    if (!name)
    {
        return {};
    }
    std::string result(name);
    std::free(name);
    return result;
#else
    return {};
#endif
}

void ReopenLocalFolder()
{
#ifdef __EMSCRIPTEN__
    editor_host_reopen_local_folder();
#endif
}

std::optional<LocalFolder> TakeOpenedLocalFolder()
{
#ifdef __EMSCRIPTEN__
    int connected = 0;
    int skipped = 0;
    char *path = editor_host_take_opened_local_folder(&connected, &skipped);
    if (!path)
    {
        return std::nullopt;
    }
    LocalFolder folder{path, connected != 0, skipped};
    std::free(path);
    return folder;
#else
    return std::nullopt;
#endif
}
} // namespace editor::host
