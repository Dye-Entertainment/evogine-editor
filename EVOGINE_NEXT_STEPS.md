# Next steps

## Highest priority

1. **Split the engine branch into pull requests.** `editor/game-dev-bindings` changes 37 files in
   9 commits; evogine allows 15 files per pull request. Suggested split, each building on its own:
   * physics2d world lifetime, contacts and queries (`eb855876`)
   * audio and save bindings (`16a1b0b5`)
   * parenting, unlit sprites, prefab spawning (`3c4afa48`, `a01d3d9d`)
   * renderer: tiled sprite bounds, sprite name changes, shadow caster culling (`72d50579`, `c09892a1`)
   * Haxe field references, plain cameras, template fields (`56d15729`, `a5c484aa`, `d5284133`)
2. Then point the editor's `evogine` submodule at the merged commits and push the editor branch.

## Incomplete or known problems

* The Inspector lists components by name after a scene is reopened, not in authored order.
* The Assets filter matches file names only, not sprite names inside atlases.
* No multi-selection in the Hierarchy or Scene view.
* Stop kills the game after two seconds; the engine should act on the quit request.
* Haxe field references allow entity indices below 2^16 and versions below 2^22.
* Audio playback has not been listened to (the test machine has no audio device).

## Next development tasks

* Multi-select and group move.
* Pause and frame-step for a running game.
* An import action in the Assets panel (copy files into the project).
