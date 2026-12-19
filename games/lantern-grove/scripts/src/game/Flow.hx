package game;

import evogine.Engine;
import evogine.Log;
import evogine.ecs.Scene;

/**
	Which scene runs: the first one (EVOGINE_SCENE, set by the editor's Play, or the title), and
	the switches the gameplay asks for. A switch happens between frames, never inside a system.
**/
class Flow {
	public static inline var TITLE = "game://scenes/title.scene.json";

	public static var scene(default, null):Scene = null;

	static var pending:Null<{path:String, spawn:String}> = null;

	public static function goTo(path:String, spawn:String = ""):Void {
		pending = {path: path, spawn: spawn};
	}

	public static function newGame():Void {
		GameState.reset();
		goTo(GameState.data.scene, GameState.data.spawn);
	}

	public static function continueGame():Void {
		if (!GameState.load()) {
			newGame();
			return;
		}
		goTo(GameState.data.scene, GameState.data.spawn);
	}

	public static function update(dt:Float):Void {
		// Loading a scene stalls a frame; don't let that one step skip timers and physics ahead
		dt = Math.min(dt, 0.1);
		if (scene == null && pending == null) {
			var first = Engine.getEnv("EVOGINE_SCENE");
			if (first != null && first != "" && first.indexOf("title") < 0) {
				// Started from the editor on a level: play it with fresh progress
				GameState.reset();
				GameState.data.scene = first;
				GameState.data.spawn = Engine.getEnv("EVOGINE_SPAWN") ?? "start";
			}
			goTo(first != null && first != "" ? first : TITLE, GameState.data.spawn);
		}
		if (pending != null) {
			var next = pending;
			pending = null;
			if (scene != null) {
				scene.dispose();
			}
			GameState.data.scene = next.path;
			if (next.spawn != "") {
				GameState.data.spawn = next.spawn;
			}
			scene = Scene.load(next.path);
			if (scene == null) {
				Log.error('Could not load the scene ' + next.path);
				return;
			}
		}
		if (scene != null) {
			scene.update(dt);
			scene.render();
		}
	}

	public static function saveForReload():Dynamic {
		return scene == null ? null : {path: scene.path, systems: scene.systemNames(), state: GameState.data};
	}

	public static function restoreAfterReload(saved:Dynamic):Void {
		if (saved == null) {
			return;
		}
		GameState.data = saved.state;
		scene = Scene.start(saved.path, saved.systems);
	}
}
