# Evogine Editor

Scene editor for the [evogine](evogine) engine. Components are defined **only** by the engine's
JSON component templates (`*/ecs/component_templates/*.json`); the editor reads them at runtime,
so adding or changing a component never requires compiling anything.

## Build (Linux)

Requires cmake >= 3.28, clang, ninja and OpenGL/X11 or Wayland development headers.

```sh
make setup            # init the evogine submodule recursively and build evogen
make configure-linux
make build-linux
make run-linux        # or ./build-linux/Debug/evogine-editor
```

`EVOGINE_DIR` defaults to the `evogine` submodule; override it to point at another checkout.

### Command line

| Option | Meaning |
| --- | --- |
| `-scene <file>` | Open a scene on start |
| `-templates "<dir>;<dir>"` | Add project template folders (saved to the settings file) |
| `-settings <file>` | Settings file (default `evogine_editor.json` in the working directory); also holds the Play settings |

## Web version (Emscripten / GitHub Pages)

Requires Emscripten (`emcc` on the PATH or `EMSDK` set), plus the tools above for evogen.

```sh
make setup-web        # init evogine with only the dependencies the web build needs, build evogen
make configure-web
make build-web        # writes build-web/index.{html,js,wasm,data}
make serve-web        # http://localhost:8000
make deploy-web       # publish to the gh-pages branch
```

`make deploy-web` builds and commits the output to the `gh-pages` branch and pushes it. GitHub
Pages serves that branch (**Settings > Pages > Source**: *Deploy from a branch*, `gh-pages`, `/ (root)`).

Differences in the browser:

* **File > Open Local Folder...** opens a folder on your computer (for example a game's
  `resources` folder) and then asks which scene to open from it. In Chrome, Edge and other
  Chromium browsers the folder stays connected: saving writes straight to the files on disk, and
  files changed on disk by other programs are picked up within a couple of seconds. After a
  reload, **File > Reopen Local Folder** reconnects it (the browser asks for permission again).
  Firefox and Safari can't write to local folders, so there the folder is imported as a copy.
  Folders such as `.git`, `node_modules`, `thirdparty` and `build-*` are skipped, as are files
  over 64 MB.
* User files live in `/projects`, stored in the browser's IndexedDB, so scenes, project templates,
  settings and the window layout survive reloads (per browser and site).
* **File > Upload Files...** copies files from your computer into a folder there;
  **File > Download Scene** and **File > Download File...** save them back to your computer.
* The engine template folders are packaged as snapshots under `/evogine/...`; edits to them
  are lost on reload, so create new templates in a project folder under `/projects`.
* Command line options can be passed as URL parameters, e.g. `?-scene=/projects/level.scene.json`.

## Making a game

The sample games are evogine's game templates, complete small games made with the editor: Haxe
gameplay on EvoGine, scenes and prefabs built in the editor.

* **Lantern Grove** (`evogine/project_templates/2d-game`), a top-down 2D adventure. Open
  `2d-game.evoproject.json` with **File > Open Project...**.
* **Skyward Shards** (`evogine/project_templates/3d-game`), a 3D platformer over floating islands,
  built from primitive shapes with Jolt physics. Open `3d-game.evoproject.json`.

Each template's README covers building, playing and the editor workflow (projects, Assets,
Scripts, F7/F8, Play, hot reload).

The web build includes their sources under `/templates/2d-game` and `/templates/3d-game`: open
one with `?-project=/templates/2d-game/2d-game.evoproject.json` or
`?-project=/templates/3d-game/3d-game.evoproject.json` (the start scene, a title screen) and add
`&-scene=/templates/3d-game/resources/scenes/meadow.scene.json` for another scene. Their scenes,
prefabs and assets can be browsed and edited, but changes there are not kept (use *Save As* into
`/projects`), and compiling scripts and Play need the desktop editor.

### 3D scenes

The Scene view has a 3D mode (the **3D** checkbox), turned on by itself for scenes with a
`PerspectiveCamera`, `MeshPrimitive`, `DirectionalLight` or 3D physics components. It draws
`MeshPrimitive` shapes (box, sphere, cylinder, capsule, plane, cone) shaded by the scene's sun,
camera frustums, light directions and collider outlines over an X/Z grid.

* Right drag orbits, middle drag (or Alt + left drag) pans, the wheel zooms, right button +
  WASD/QE flies. **F** frames the selection, **Home** the whole scene.
* Click selects (Ctrl+click adds), dragging moves the selection over the level plane, and the
  X/Y/Z handles lock an axis. **Snap** rounds to a step.
* **Entity > 3D Object / Light / Camera (Perspective)** create shapes, a directional or point
  light and a camera where the view is looking. **Entity > Fit Collider to Shape** gives the
  selected shapes a `Rigidbody` (static when new) and a matching `BoxCollider`,
  `SphereCollider` or `CapsuleCollider`.
* Prefabs dragged from Assets land on the ground under the cursor.
* In the Inspector, `MeshPrimitive.shape` is a dropdown and colour fields (`color`, `emissive`,
  `diffuse`, ...) have colour pickers.

When a scene is opened, a `templates` folder next to it is added as a project template folder
automatically.

### Sprites in the Scene view

Any component with a `texture` text property (`Char` with `array_count`) is drawn as a textured quad:

| Property | Meaning |
| --- | --- |
| `texture` | Image path, relative to the scene file (or absolute) |
| `halfExtents` (`FVec2`) | Half the size in world units (default 0.5, 0.5) |
| `tint` (`FVec4`) | Color multiplier, RGBA 0..1 |
| `layer` (`Int32`) | Draw order, lower first |
| `flipX` (`Bool`) | Mirror horizontally |

Images are reloaded when they change on disk. Missing images show as a magenta quad.

### Sprite Slicer atlases

The engine's `Sprite` component draws one sprite from an atlas exported by Sprite Slicer (a `.json`
plus its `.png`), and `SpriteAnimator` plays one of the atlas's animations. The Scene view previews
both:

| Property | Meaning |
| --- | --- |
| `Sprite.atlas` | Atlas `.json` path, relative to the scene file (a `game://` prefix is ignored) |
| `Sprite.sprite` | Sprite id or name, used when the entity has no `SpriteAnimator` |
| `Sprite.pixelsPerUnit` | Atlas pixels per world unit; the sprite is centered on its untrimmed size |
| `Sprite.tint`, `flipX`, `flipY` | Color multiplier and mirroring |
| `Sprite.drawMode` | *Simple*, *Sliced* (nine-slice: the middle stretches) or *Tiled* (the middle repeats); Sliced and Tiled use the sprite's `border` from the atlas |
| `Sprite.size` | Size in world units for Sliced and Tiled; 0 uses the sprite's own size |
| `SpriteAnimator.animation` | Animation key or name; frame timing, `loop` and `reverse` come from the atlas |
| `SpriteAnimator.playing`, `speed`, `time` | Plays with the editor clock while `playing`, otherwise shows the frame at `time` |

The atlas format is described in `evogine/src/backend/nlohmannjson/resource/readers/sprite_atlas/format.md`.

### Tiled maps

A component with a `tilemap` text property (for example a game's own `MapInfo` component) draws
that Tiled JSON map in the Scene view, below every sprite, with the map's top-left corner on the
entity and one world unit per map pixel (y up). Tile layers must be uncompressed; tilesets can be
embedded or external JSON (`.tsj`); layers inside group layers are drawn too. The map is reloaded
when its file changes on disk.

The objects of the map's object layers (the spawn points, doors, signs and NPCs games such as
Small Cap and Critter Cap read from their maps) are outlined over it, labelled with their name or,
if unnamed, their type: rectangles, ellipses, points, polygons, polylines and tile objects, with
their rotation. **Map Objects** in the Scene view's toolbar turns them off; **Labels** hides the
names.

### Playing the game

**Game > Play** (Ctrl+P) starts your game from the editor, and **Play From Here** in the Scene
view's right-click menu starts it at the clicked point of a Tiled map. The game runs as its own
program: its output appears in the Log as `[game]` lines, **Game > Stop** (Ctrl+P again) ends it,
and closing the editor ends it too. It plays the game's last build: rebuild the game after
changing its code; maps and other resources are read from disk as usual. Desktop only.

Set it up in **File > Settings > Game**: the executable (for example
`../small-cap/build-linux/Release/small-cap`), the working folder (empty: the executable's
folder), arguments and environment variables (one `NAME=value` per line). **Use preset** fills in
the environment for Small Cap or Critter Cap, which skip their title screen and start on a given
map and tile:

```
SMALLCAP_AUTOSTART=1
SMALLCAP_MAP=${map}
SMALLCAP_POS=${tileX},${tileY}
```

Arguments and values may use these placeholders:

| Placeholder | Value |
| --- | --- |
| `${map}`, `${mapFile}` | The Tiled map's name (file name without `.json`) and path: the clicked map, else the selected entity's, else the scene's first |
| `${tileX}`, `${tileY}` | The clicked point in map tiles, y down (Play From Here) |
| `${mapX}`, `${mapY}` | The clicked point in map pixels, y down (Play From Here) |
| `${x}`, `${y}` | The clicked point in scene units (Play From Here) |
| `${scene}` | The scene file |

An argument or line whose placeholder has no value is left out, so plain Play starts the game
on the map without a position. The scene is saved before playing unless that option is turned
off. **Game > Pause** (Ctrl+Shift+P) freezes the running game where it is and **Resume** lets it go on.
Stop asks the game to quit (engine games close on it, in about a second) and ends it if it is
still running two seconds later.

### Importing files

Right-click a folder in **Assets** and choose **Import File...** to copy a file into it (a number is
added to the name if it is taken). Importing a Sprite Slicer atlas `.json` also copies the image
it names (`meta.image`) when that is a relative path.

### Text in the Scene view

A component with a `text` property (`Char` with `array_count`) draws that text at its entity, over the
sprites, so titles, menus and HUD labels can be laid out where the game will show them:

| Property | Meaning |
| --- | --- |
| `text` | The text |
| `scale` (`Float`) | Size: about 10 world units of font per unit of scale (default 1) |
| `color` or `tint` (`FVec4`) | Colour, RGBA 0..1 |
| `align` (`Int32`) | 0 left (default), 1 centre, 2 right of the entity |

The editor draws it with its own font: the game's font may be a little wider or narrower. Clicking
the text selects the entity.

### Gizmos

With **Shapes** on, the Scene view also draws:

* **Joints**: any component with a `connectedEntity` reference (the 2D and 3D joints) draws a line
  from its `anchor` to the connected entity's `connectedAnchor`, both in their entity's local frame.
* **2D spot lights**: a component with `radius` and `outerAngle` (`SpotLight2D`) draws its cone along
  the entity's local +X axis, with the `innerAngle` edges inside it.
* Shapes from `halfExtents` and `radius` properties, as before (colliders, `PointLight2D`, `ShadowCaster2D`).

### Enum properties

Integer properties that hold an engine enum are edited with a dropdown: `Sprite.drawMode`,
`Rigidbody.bodyType`, `HingeJoint.motorMode`, `SliderJoint.motorMode` and `PostProcessing.tonemapper`.

## How templates are used

* Engine template folders are discovered at configure time and baked into the binary; project
  folders are added in **File > Settings** or with `-templates`. Later folders override earlier
  ones, so a project can override an engine component.
* The layout of every component is computed the same way evogen generates the struct: properties
  in alphabetical order with natural C++ alignment, defaults parsed from the `default` strings.
  Component data is therefore byte-compatible with the compiled `ecs::components::*` structs and
  with `ecs::Scene::Assign(entity, componentId, size)`.
* Types the editor cannot represent (`std::map`, `resource::AssetProxy<...>`, ...) are shown as
  runtime-managed and are not stored in scene files.
* `std::vector` properties (for example the vertices of `PolygonCollider` and `ChainCollider`) are
  runtime-managed as well, so those shapes are not drawn or edited in the Scene view.
* Template files are watched; edits on disk are reloaded automatically and existing component
  values are migrated by property name. Values whose property was removed or changed type are kept
  as *orphaned values* and written back on save until discarded.
* The **Component Templates** panel creates, edits, renames and deletes template files, shows the
  computed offsets and the struct evogen will generate, and checks that the file name maps to the
  component name the way `GENERATE_ECS_HEADER` expects (`rigidbody_2d.json` -> `Rigidbody2D`).

## Scene format (`*.scene.json`)

```json
{
  "format": "evogine-scene",
  "version": 1,
  "systems": ["game.systems.PlayerSystem"],
  "entities": [
    {
      "id": 1,
      "name": "Player",
      "parent": 0,
      "components": {
        "Transform": { "localPosition": [0.0, 1.0, 0.0], "localRotation": [0.0, 0.0, 0.0, 1.0] },
        "RectangleCollider": { "halfExtents": [0.5, 0.5], "center": [0.0, 0.0] }
      }
    }
  ]
}
```

Entities are stored in hierarchy pre-order, `parent` 0 means root. Values are keyed by property
name; vectors are arrays, `Char[N]` properties are strings and `ecs::EntityID` properties hold
editor entity ids.

`systems` lists the systems a game runs for the scene, in order (for a script runtime, class
names). Edit it in the Inspector while no entity is selected (**Scene Systems**); it is left out
of the file when empty.

### Loading a scene in a game

The engine reads these files with `ecs::LoadSceneFile` (`ecs/core/scene_file.h`): it creates one
entity per file entity, with a `Name`, its components filled field by field from the game's own
component templates (fields the file leaves out keep their defaults) and its parent link. The
returned `SceneFile` maps file ids to the new entities and holds the `systems` names and any
warnings:

```cpp
std::string error;
const auto file = ecs::LoadSceneFile(resource::AssetPath("levels/village.scene.json"), scene, error);
if (!file)
{
    // error says why
}
const ecs::EntityID elder = file->entities.at(4); // the file's entity id 4
```

So the game must register every component the scene uses (its `component_templates` folder must
be the one the editor shows), and add the folder with the scene files to its resources.
