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
| `-settings <file>` | Settings file (default `evogine_editor.json` in the working directory) |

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
