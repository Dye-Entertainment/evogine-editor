# EvoGine feature matrix

Status as checked while making Lantern Grove. **New** marks what this mission added. "Partial"
says what is missing.

## Editor: scenes and entities

| Feature | Status |
| --- | --- |
| Hierarchy with parenting by drag and drop, rename, delete, duplicate | Existing |
| Undo / redo of edits | Existing |
| Scene load / save / save as / new (`*.scene.json`) | Existing |
| Scene systems list (the Haxe systems a scene runs) | Existing |
| Scene view: pan, zoom, select, move gizmo, sprite and tiled-map preview | Existing |
| Snapping, camera view frame | **New** |
| Prefabs: save, place by dragging, edit, spawn from scripts | **New** |
| Multi-selection: Ctrl+click in Hierarchy and Scene view; move, duplicate, delete as a group; undo keeps it | **New** |
| Text preview: components with a `text` property (game labels) drawn and clickable | **New** |

## Inspector

| Feature | Status |
| --- | --- |
| Add / remove components from JSON templates, Enter adds the first match | Existing |
| Number, vector, colour, bool, text, entity, enum fields | Existing |
| Sprite / animation pickers with previews | **New** |
| Runtime-only and opaque fields hidden (Show hidden fields), not saved while default | **New** |
| Game component templates from the project (`component_templates`) | **New** (through the project) |
| Component order kept as authored | Partial: Transform first after a reload, the rest by name (files store components by name) |

## Assets

| Feature | Status |
| --- | --- |
| Assets panel over the project's mounts and scripts | **New** |
| Atlas sprite and animation thumbnails, drag into scene or onto fields | **New** |
| Image previews, reload on change | Existing (images, maps) |
| Filter by file name, and by sprite and animation name inside atlases | **New** |
| Import File... on any Assets folder: copies a file in (numbered if the name is taken); atlases bring their image | **New** |
| Missing asset detection | Partial: missing images draw magenta |

## Scripting (Haxe → JS on QuickJS)

| Feature | Status |
| --- | --- |
| Typed components generated from the templates (`X.on/of/add/all`) | Existing |
| Systems with added/update/render/removed, scene file systems list | Existing |
| Input actions (keyboard, gamepad, axes) | Existing |
| Hot reload: F7 while the game runs swaps its scripts; Lantern Grove keeps its scene and progress | Existing in engine, **verified** |
| Audio, save slots, 2D contacts and queries, parenting, prefab spawning | **New** |
| Vector fields on recycled entities | **Fixed** |
| Compile from the editor (F7), errors in the Log with jump to line | **New** |
| Create a system from the Scripts panel | **New** |
| Script errors: once per system with its phase and stack; the scene keeps running | **New** (engine) |
| Script error lines mapped to the Haxe file and line through the source map, double-click opens | **New** |
| Debugger / breakpoints | Missing |

## Workflow

| Feature | Status |
| --- | --- |
| Projects (`*.evoproject.json`), Project Settings | **New** |
| Build game (F8), Play (Ctrl+P) builds and runs the current scene | **New** / Existing |
| Game output in the Log | Existing |
| Pause / resume a running game (Ctrl+Shift+P, freezes the process) | **New** (Linux and macOS); frame step missing |
| Stop | Existing: the game quits on SIGTERM in about a second, and is killed if not after 2 s |
| Export / packaging | Missing (games build with CMake) |

## Engine systems used by the game

| System | Status |
| --- | --- |
| 2D sprites, atlases, animation, tiled/sliced draw | Works; tiled bounds **fixed** |
| 2D lighting and shadows | Works; caster culling **added** |
| Box2D physics, triggers | Works; contacts exposed to scripts **new** |
| Cameras with controller (follow, bounds, shake) | Works |
| Plain cameras | **Fixed** |
| Audio | Bound to scripts; not heard in testing (no audio device on the test machine) |
| Save slots | Works |
