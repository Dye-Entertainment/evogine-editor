# EvoGine progress

The mission: make EvoGine Editor a real game development environment and prove it by making a
game with it. That game is **Lantern Grove**, now evogine's 2D game template, `evogine/project_templates/2d-game`: gameplay in Haxe,
compiled to JavaScript and run by the engine's QuickJS runtime, on the C++ EvoGine engine.

The work is on master in both repositories (fast-forwarded on 2026-12-19):

* editor: `master`, from `53d240e` (developed on `mission/game-dev-environment`)
* engine (`evogine` submodule): evogine `master` at `d5517e53`, from `acbf94b6` (developed on `editor/game-dev-bindings`)

## Editor work

| Commit | What it gives game makers |
| --- | --- |
| `90e73cc` Open game projects | `*.evoproject.json` projects: game:// mounts, template folders, scene and prefab folders, Haxe sources. F7 compiles the Haxe scripts and F8 builds the game, with errors in the Log (double-click opens the file at the line); Play builds first. The Scripts panel lists the project's Haxe systems, adds them to a scene and creates new ones from a template. **File > Project Settings** edits the project. |
| `15b180e` Assets panel | Browses the project's mounts and scripts. Atlases open into sprite and animation thumbnails that drop into the Scene view as entities or onto Sprite/SpriteAnimator fields. Image hover previews; scenes and scripts open on double-click. Sprite and animation fields get a preview and a picker. Scene view snapping, and the camera's view drawn around cameras. |
| `2f18093` Prefabs | **Save as Prefab** in the Hierarchy's context menu writes an entity and its children to `.prefab.json`. Prefabs drag from Assets into the Scene view (undoable) and open for editing on double-click. Rigidbody2D's body type is a dropdown. |
| `2bd9859` Grove level | The first level built in the editor, and the label glyph reuse it needed. |
| `02870ba` Inspector clean-up | Runtime-only fields (engine caches, world transforms, physics handles) and opaque fields hide behind **Show hidden fields**. The serializer leaves hidden fields out of scene files while they hold their default, so files no longer fill up with runtime state. |
| `73d8a90` Title, ruins and ending | Three more scenes built in the editor, the project's start scene set in Project Settings. |
| `5389423` Text in the Scene view | Components with a `text` property (the game's Label) are drawn with their scale, colour and alignment and can be clicked, so menus and titles are laid out by eye. |

## Engine work (evogine)

| Commit | Change |
| --- | --- |
| `eb855876` | physics2d: the Box2D world can be freed and made again (needed for scene switching); bodies keep their Transform z; `evogine.World2D` gives scripts contacts, triggers and queries. |
| `16a1b0b5` | Haxe `Audio` (play, loop, stop sounds) and `Save` (save slots) bindings. |
| `3c4afa48` | `Entity.parent` from scripts; `Sprite.unlit` for HUD and text in lit scenes. |
| `a01d3d9d` | `Prefab.spawn(path)` instantiates prefabs into the running scene. |
| `72d50579` | Large tiled/sliced sprites no longer vanish (they were culled with unit-quad bounds); changing `Sprite.sprite` at runtime takes effect. |
| `c09892a1` | 2D lighting skips shadow casters no shadow light reaches, so big levels stay under the occluder limit. |
| `56d15729` | **Haxe field references kept only 16 bits of the entity id.** Vector and array fields (position, tint, colour…) of any recycled entity read `undefined` and dropped writes. They now keep the version. |
| `a5c484aa` | Runtime-only template fields are marked `editorvisible: false`; new cameras get usable near/far planes. |
| `d5284133` | Scenes whose camera has no CameraController render (they drew nothing). |
| `d5517e53` | A Haxe system that throws is reported once with its phase, scene and stack, and the scene runs on (it used to escape `Scene.load` and repeat every frame). Project templates write source maps. |

## Bugs found by making the game

Every one of these was found by playing or building Lantern Grove, and fixed at its source:

1. The grove's ground disappeared once its centre left the view (sprite culling bounds).
2. 2D lighting dropped shadows with an "occluder overflow" warning in a tree-filled level.
3. The HUD sat behind trees: the camera controller put the camera at the player's depth. Fixed in
   the scene through the editor (controller offset z = -10), after the Inspector learned to hide
   noise and show the fields that matter.
4. Changing a sprite's name at runtime (ember counter, hearts, gate) did nothing.
5. Toast text lost letters ("A GATE HAS O ENED"): the Haxe field-reference packing bug above.
6. A new scene with a plain camera rendered nothing.
7. Cameras created in the editor had zero near/far planes.
8. Loading a scene with an unknown spawn id put the player at the origin among enemies.
9. A long frame (scene load) let a frame delta of seconds through gameplay.

## Build and test results (latest)

* `make build-linux` (editor): passes.
* Lantern Grove: `cmake --build build-linux` passes; `haxe build.hxml` compiles without warnings.
* evogine unit tests (`make build-test run-test TEST=unit-tests PLATFORM=linux TOOLCHAIN=clang CONFIGURATION=Debug`):
  **All tests passed (792 test cases)**.
* Playthrough under Xvfb with scripted input: title → New Game → grove (2 shrines) → gate →
  ruins → heart shrine → ending → title; Continue restores the save; finishing clears it.

## Final build and test results (2026-12-19)

| Check | Result |
| --- | --- |
| Editor `make build-linux` | Builds, 0 errors (the warnings come from evogine/SDL headers and were already there) |
| Game `cmake --build build-linux` (Haxe compile + link) | Builds |
| `haxe build.hxml` (with source maps) | Builds |
| evogine unit tests (`make run-test TEST=unit-tests PLATFORM=linux`) | All tests passed (445129 assertions in 792 test cases) |
| Playthrough title > grove > ruins > end > title, Continue, death/respawn, hot reload | Works (screenshots under Xvfb) |
| Script error in a system | Logged once with its stack, mapped to TitleSystem.hx:34 in the editor Log; the scene keeps running |
| Pause / Resume / Stop from the Game menu | Paused frames identical over 2 s, running frames differ; Stop ends a paused game |
