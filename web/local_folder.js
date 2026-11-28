// Local folders for the web editor (linked with --pre-js).
//
// "Open Local Folder..." copies a folder from the user's computer into the in-memory file system
// at /local/<folder name>. Where the browser has the File System Access API (Chromium), the copy
// stays connected: files the editor writes there are written back to disk, and files changed on
// disk (by Tiled, an image editor, a script, ...) are read in again. Elsewhere the folder is
// imported once and saves stay in the browser.
(function () {
    'use strict';

    const ROOT = '/local';
    const SYNC_INTERVAL_MS = 1500;
    const MAX_FILE_BYTES = 64 * 1024 * 1024;
    const MAX_TOTAL_BYTES = 768 * 1024 * 1024;
    const MAX_FILES = 20000;
    const SKIPPED_DIRECTORIES = new Set(['.git', '.cache', '.idea', '.vs', '.vscode', 'node_modules',
                                         '__pycache__', 'thirdparty', 'site']);
    const SKIPPED_DIRECTORY_PREFIXES = ['build-', 'build_', 'cmake-'];
    const HANDLE_DATABASE = 'evogine-editor-local-folder';
    const HANDLE_STORE = 'handles';
    const HANDLE_KEY = 'last';

    const folder = {
        handle: null,     // FileSystemDirectoryHandle while connected
        mount: null,      // /local/<name>
        files: new Map(), // in-memory path -> {handle, diskModified, memoryModified}
        busy: false,
        ready: null,      // {path, writable, skipped} waiting for the editor to pick up
        storedHandle: null
    };

    function isSkippedDirectory(name) {
        return SKIPPED_DIRECTORIES.has(name) || name === 'build' ||
               SKIPPED_DIRECTORY_PREFIXES.some(prefix => name.startsWith(prefix));
    }

    function memoryModified(path) {
        return FS.stat(path).mtime.getTime();
    }

    function writeToMemory(path, data) {
        FS.mkdirTree(path.substring(0, path.lastIndexOf('/')));
        FS.writeFile(path, data);
    }

    function clearMount(mount) {
        if (!FS.analyzePath(mount).exists) {
            return;
        }
        const remove = path => {
            for (const name of FS.readdir(path)) {
                if (name === '.' || name === '..') {
                    continue;
                }
                const child = path + '/' + name;
                if (FS.isDir(FS.stat(child).mode)) {
                    remove(child);
                    FS.rmdir(child);
                } else {
                    FS.unlink(child);
                }
            }
        };
        remove(mount);
    }

    function openDatabase() {
        return new Promise((resolve, reject) => {
            const request = indexedDB.open(HANDLE_DATABASE, 1);
            request.onupgradeneeded = () => request.result.createObjectStore(HANDLE_STORE);
            request.onsuccess = () => resolve(request.result);
            request.onerror = () => reject(request.error);
        });
    }

    async function storeHandle(handle) {
        try {
            const database = await openDatabase();
            database.transaction(HANDLE_STORE, 'readwrite').objectStore(HANDLE_STORE).put(handle, HANDLE_KEY);
        } catch (error) {
            console.warn('Could not remember the local folder', error);
        }
    }

    async function loadStoredHandle() {
        if (!window.showDirectoryPicker || !window.indexedDB) {
            return;
        }
        try {
            const database = await openDatabase();
            const request = database.transaction(HANDLE_STORE).objectStore(HANDLE_STORE).get(HANDLE_KEY);
            request.onsuccess = () => { folder.storedHandle = request.result || null; };
        } catch (error) {
            console.warn('Could not read the remembered local folder', error);
        }
    }

    // Copies a connected folder into memory and starts keeping both sides in step
    async function connect(handle) {
        const mount = ROOT + '/' + handle.name;
        const files = new Map();
        const stats = {count: 0, bytes: 0, skipped: 0};
        clearMount(mount);
        FS.mkdirTree(mount);
        const walk = async (directory, path) => {
            for await (const [name, entry] of directory.entries()) {
                const child = path + '/' + name;
                if (entry.kind === 'directory') {
                    if (isSkippedDirectory(name)) {
                        continue;
                    }
                    FS.mkdirTree(child);
                    await walk(entry, child);
                    continue;
                }
                const file = await entry.getFile();
                if (file.size > MAX_FILE_BYTES || stats.count >= MAX_FILES ||
                    stats.bytes + file.size > MAX_TOTAL_BYTES) {
                    stats.skipped++;
                    continue;
                }
                writeToMemory(child, new Uint8Array(await file.arrayBuffer()));
                files.set(child, {handle: entry, diskModified: file.lastModified, memoryModified: memoryModified(child)});
                stats.count++;
                stats.bytes += file.size;
            }
        };
        await walk(handle, mount);
        folder.handle = handle;
        folder.mount = mount;
        folder.files = files;
        folder.storedHandle = handle;
        storeHandle(handle);
        console.log('Opened local folder ' + handle.name + ': ' + stats.count + ' files' +
                    (stats.skipped ? ', ' + stats.skipped + ' skipped (too large or too many)' : ''));
        folder.ready = {path: mount, writable: true, skipped: stats.skipped};
    }

    async function fileHandleFor(path) {
        const parts = path.substring(folder.mount.length + 1).split('/');
        let directory = folder.handle;
        for (const part of parts.slice(0, -1)) {
            directory = await directory.getDirectoryHandle(part, {create: true});
        }
        return directory.getFileHandle(parts[parts.length - 1], {create: true});
    }

    // Files the editor wrote since the last pass go to disk
    async function writeBack() {
        const visit = async path => {
            for (const name of FS.readdir(path)) {
                if (name === '.' || name === '..') {
                    continue;
                }
                const child = path + '/' + name;
                const stat = FS.stat(child);
                if (FS.isDir(stat.mode)) {
                    if (!isSkippedDirectory(name)) {
                        await visit(child);
                    }
                    continue;
                }
                const modified = stat.mtime.getTime();
                const known = folder.files.get(child);
                if (known && known.memoryModified === modified) {
                    continue;
                }
                const handle = known ? known.handle : await fileHandleFor(child);
                const writable = await handle.createWritable();
                await writable.write(FS.readFile(child));
                await writable.close();
                const file = await handle.getFile();
                folder.files.set(child, {handle: handle, diskModified: file.lastModified, memoryModified: modified});
                console.log('Saved ' + child.substring(ROOT.length + 1) + ' to disk');
            }
        };
        await visit(folder.mount);
    }

    // Files changed on disk by other programs replace the in-memory copy
    async function readBack() {
        for (const [path, known] of folder.files) {
            const file = await known.handle.getFile();
            if (file.lastModified === known.diskModified) {
                continue;
            }
            writeToMemory(path, new Uint8Array(await file.arrayBuffer()));
            known.diskModified = file.lastModified;
            known.memoryModified = memoryModified(path);
        }
    }

    async function sync() {
        if (!folder.handle || folder.busy) {
            return;
        }
        folder.busy = true;
        try {
            await writeBack();
            await readBack();
        } catch (error) {
            if (error && error.name === 'NotAllowedError') {
                console.warn('Lost access to the local folder; open it again to keep saving to disk');
                folder.handle = null;
            } else {
                console.warn('Local folder sync failed', error);
            }
        } finally {
            folder.busy = false;
        }
    }

    // Browsers without the File System Access API: a one-time copy through a folder input
    function importCopy() {
        const input = document.createElement('input');
        input.type = 'file';
        input.webkitdirectory = true;
        input.onchange = async () => {
            let mount = null;
            let skipped = 0;
            for (const file of input.files) {
                const parts = file.webkitRelativePath.split('/');
                if (parts.slice(0, -1).some(isSkippedDirectory) || file.size > MAX_FILE_BYTES) {
                    skipped++;
                    continue;
                }
                if (!mount) {
                    mount = ROOT + '/' + parts[0];
                    clearMount(mount);
                }
                writeToMemory(ROOT + '/' + parts.join('/'), new Uint8Array(await file.arrayBuffer()));
            }
            if (mount) {
                folder.ready = {path: mount, writable: false, skipped: skipped};
            }
        };
        input.click();
    }

    Module.editorOpenLocalFolder = async function () {
        if (!window.showDirectoryPicker) {
            importCopy();
            return;
        }
        try {
            const handle = await window.showDirectoryPicker({id: 'evogine-editor', mode: 'readwrite'});
            await connect(handle);
        } catch (error) {
            if (!error || error.name !== 'AbortError') {
                console.error('Opening the local folder failed', error);
            }
        }
    };

    Module.editorReopenLocalFolder = async function () {
        const handle = folder.storedHandle;
        if (!handle) {
            return;
        }
        try {
            const permission = await handle.requestPermission({mode: 'readwrite'});
            if (permission !== 'granted') {
                console.warn('Access to ' + handle.name + ' was not granted');
                return;
            }
            await connect(handle);
        } catch (error) {
            console.error('Reopening the local folder failed', error);
        }
    };

    Module.editorStoredLocalFolderName = function () {
        return folder.storedHandle && !folder.handle ? folder.storedHandle.name : '';
    };

    Module.editorTakeOpenedLocalFolder = function () {
        const ready = folder.ready;
        folder.ready = null;
        return ready;
    };

    Module.editorSyncLocalFolder = sync;

    loadStoredHandle();
    setInterval(sync, SYNC_INTERVAL_MS);
    document.addEventListener('visibilitychange', () => {
        if (document.visibilityState === 'hidden') {
            sync();
        }
    });
})();
