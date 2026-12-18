package game.systems;

import components.SceneInfo;
import evogine.Audio;
import evogine.ecs.System;

/** Loops the music the scene's SceneInfo names, for as long as the scene runs **/
class MusicSystem extends System {
	var handle = -1.0;

	override function added():Void {
		for (info in SceneInfo.all()) {
			if (info.music != "") {
				handle = Audio.loop(info.music, 0.45);
				break;
			}
		}
	}

	override function removed():Void {
		if (handle >= 0) {
			Audio.stop(handle);
			handle = -1;
		}
	}
}
