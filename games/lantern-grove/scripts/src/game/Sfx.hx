package game;

import evogine.Audio;

class Sfx {
	public static inline var PICKUP = "game://sounds/pickup.wav";
	public static inline var HURT = "game://sounds/hurt.wav";
	public static inline var BURST = "game://sounds/burst.wav";
	public static inline var SHRINE = "game://sounds/shrine.wav";
	public static inline var WISP = "game://sounds/wisp.wav";
	public static inline var GATE = "game://sounds/gate.wav";
	public static inline var SELECT = "game://sounds/select.wav";

	public static function play(path:String, volume:Float = 1.0, pitch:Float = 1.0):Void {
		Audio.play(path, volume, pitch);
	}
}
