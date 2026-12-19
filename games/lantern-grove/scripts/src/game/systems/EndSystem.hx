package game.systems;

import evogine.Input;
import evogine.ecs.System;
import game.Flow;
import game.GameState;

/** The closing scene: any confirm press returns to the title once the text had time to show **/
class EndSystem extends System {
	var time = 0.0;

	override function added():Void {
		PlayerSystem.setUpInput();
		GameState.clear();
	}

	override function update(dt:Float):Void {
		time += dt;
		if (time > 1.5 && (Input.isPressed(PlayerSystem.INTERACT) || Input.isPressed(PlayerSystem.BURST))) {
			Flow.goTo(Flow.TITLE);
		}
	}
}
