package game.systems;

import components.Label;
import components.Transform;
import evogine.Input;
import evogine.ecs.Entity;
import evogine.ecs.System;
import game.Actors;
import game.Flow;
import game.GameState;
import game.Sfx;

/**
	The title menu: the entities MenuNew and MenuContinue (Labels) and the Cursor label that
	points at the selected one.
**/
class TitleSystem extends System {
	static inline var UP = "menu_up";
	static inline var DOWN = "menu_down";

	var options:Array<Entity> = [];
	var enabled:Array<Bool> = [];
	var selected = 0;
	var cursor:Entity = Entity.NONE;
	var time = 0.0;

	override function added():Void {
		PlayerSystem.setUpInput();
		if (!Input.hasAction(UP)) {
			Input.addAction(UP, Button, "key:Up,key:W,gamepad:DpadTop");
			Input.addAction(DOWN, Button, "key:Down,key:S,gamepad:DpadBottom");
		}
		var hasSave = GameState.hasSave();
		options = [Actors.first("MenuContinue"), Actors.first("MenuNew")];
		enabled = [hasSave, true];
		cursor = Actors.first("Cursor");
		selected = hasSave ? 0 : 1;
		for (i in 0...options.length) {
			var label = options[i] == Entity.NONE ? null : Label.of(options[i]);
			if (label != null && !enabled[i]) {
				label.color.x *= 0.4;
				label.color.y *= 0.4;
				label.color.z *= 0.4;
			}
		}
	}

	override function update(dt:Float):Void {
		time += dt;
		if (Input.isPressed(UP) || Input.isPressed(DOWN)) {
			var step = Input.isPressed(UP) ? -1 : 1;
			var next = selected;
			for (_ in 0...options.length) {
				next = (next + step + options.length) % options.length;
				if (enabled[next]) {
					break;
				}
			}
			if (next != selected) {
				selected = next;
				Sfx.play(Sfx.SELECT, 0.6);
			}
		}
		var option = options[selected];
		if (cursor != Entity.NONE && option != Entity.NONE) {
			var to = Transform.on(cursor).localPosition;
			var from = Transform.on(option).localPosition;
			to.y = from.y;
			to.x = from.x - LabelSystem.measure(Label.on(option).text, Label.on(option).scale, Label.on(option).spacing) / 2 - 10
				+ Math.sin(time * 6) * 1.5;
		}
		if (Input.isPressed(PlayerSystem.INTERACT) || Input.isPressed(PlayerSystem.BURST)) {
			Sfx.play(Sfx.SELECT, 0.8, 1.5);
			if (selected == 0) {
				Flow.continueGame();
			} else {
				Flow.newGame();
			}
		}
	}
}
