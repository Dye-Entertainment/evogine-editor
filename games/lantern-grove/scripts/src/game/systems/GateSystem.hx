package game.systems;

import components.Gate;
import components.Sprite;
import evogine.ecs.Ecs;
import evogine.ecs.System;
import game.Actors;
import game.Flow;
import game.GameState;
import game.Sfx;

/**
	Gates open once enough shrines are lit and lead to another scene. A closed gate's blocking
	collider is its child entity named GateBar, removed when the gate opens.
**/
class GateSystem extends System {
	static inline var ENTER_DISTANCE = 12.0;
	static inline var NEAR_DISTANCE = 34.0;

	override function added():Void {
		for (gate in Gate.all()) {
			if (GameState.data.lit.length >= gate.requiredShrines) {
				open(gate, false);
			}
		}
	}

	override function update(dt:Float):Void {
		var players = scene.get(PlayerSystem);
		if (players == null || !players.player.valid) {
			return;
		}
		var hud = scene.get(HudSystem);
		for (gate in Gate.all()) {
			if (!gate.open && GameState.data.lit.length >= gate.requiredShrines) {
				open(gate, true);
				if (hud != null) {
					hud.toast("A GATE HAS OPENED", 2.0);
				}
			}
			var distance = Actors.distance(gate.entity, players.player);
			if (!gate.open) {
				if (distance < NEAR_DISTANCE && hud != null) {
					hud.hint('LIGHT ' + gate.requiredShrines + ' SHRINES TO OPEN');
				}
				continue;
			}
			if (distance < ENTER_DISTANCE && gate.targetScene != "") {
				Sfx.play(Sfx.GATE, 0.8);
				Flow.goTo(gate.targetScene, gate.targetSpawn);
			}
		}
	}

	function open(gate:Gate, announce:Bool):Void {
		gate.open = true;
		var sprite = Sprite.of(gate.entity);
		if (sprite != null) {
			sprite.sprite = "gate_open";
		}
		for (entity in Ecs.query(components.Name.ID)) {
			if (Ecs.parent(entity) == gate.entity && components.Name.on(entity).name == "GateBar") {
				Ecs.destroy(entity);
			}
		}
		if (announce) {
			Sfx.play(Sfx.GATE, 0.8);
		}
	}
}
