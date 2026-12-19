# Next steps

## Incomplete or known problems

* After a scene is reopened the Inspector shows the Transform first and the other components by name;
  keeping authored order needs an ordered `components` in the scene format.
* Multi-selection has no box select, and the Inspector edits only the primary entity.
* Haxe field references allow entity indices below 2^16 and versions below 2^22.
* Audio playback has not been listened to (the test machine has no audio device).

## Next development tasks

* Box select in the Scene view; editing a field on every selected entity at once.
* Frame-step for a paused game (needs a command channel to the game; pause freezes the process).
* Asset import settings (pixels per unit, filtering) and converting formats on import.
