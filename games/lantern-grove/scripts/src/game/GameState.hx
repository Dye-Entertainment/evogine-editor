package game;

import evogine.Log;
import evogine.Save;

typedef SaveData = {
	var scene:String;
	var spawn:String;
	var health:Int;
	var maxHealth:Int;
	var embers:Int;
	var lit:Array<String>;
}

/** The progress that outlives a scene: carried between scenes and written to the save slot **/
class GameState {
	public static inline var SLOT = "progress";
	public static inline var FIRST_SCENE = "game://scenes/grove.scene.json";

	public static var data:SaveData = fresh();

	public static function fresh():SaveData {
		return {
			scene: FIRST_SCENE,
			spawn: "start",
			health: 5,
			maxHealth: 5,
			embers: 0,
			lit: []
		};
	}

	public static function reset():Void {
		data = fresh();
	}

	public static function isLit(id:String):Bool {
		return data.lit.indexOf(id) >= 0;
	}

	public static function light(id:String):Void {
		if (!isLit(id)) {
			data.lit.push(id);
		}
	}

	public static function hasSave():Bool {
		return Save.exists(SLOT);
	}

	/** Forgets the saved progress, once the game is finished **/
	public static function clear():Void {
		Save.remove(SLOT);
		reset();
	}

	public static function save():Void {
		if (!Save.write(SLOT, haxe.Json.stringify(data))) {
			Log.warning("Could not write the save game");
		}
	}

	public static function load():Bool {
		var text = Save.read(SLOT);
		if (text == null) {
			return false;
		}
		try {
			var loaded:SaveData = haxe.Json.parse(text);
			if (loaded.lit == null || loaded.scene == null) {
				return false;
			}
			data = loaded;
			return true;
		} catch (e:Dynamic) {
			Log.warning('The save game is damaged: $e');
			return false;
		}
	}
}
