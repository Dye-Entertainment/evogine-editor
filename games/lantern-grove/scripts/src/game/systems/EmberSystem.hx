package game.systems;

import components.Ember;
import components.Transform;
import evogine.ecs.Node;
import evogine.ecs.System;
import game.Actors;
import game.GameState;
import game.Sfx;

class EmberNode implements Node {
	var transform:Transform;
	var ember:Ember;
}

/** Embers bob in place and are collected when the keeper walks over them **/
class EmberSystem extends System {
	static inline var PICKUP_DISTANCE = 10.0;

	override function added():Void {
		for (node in EmberNode.all()) {
			node.ember.phase = Math.random() * Math.PI * 2;
		}
	}

	override function update(dt:Float):Void {
		var players = scene.get(PlayerSystem);
		if (players == null || !players.player.valid) {
			return;
		}
		var contacts = scene.get(ContactSystem);
		var touched = contacts == null ? [] : contacts.touching(players.player);
		for (node in EmberNode.all()) {
			node.ember.phase += dt * 4;
			node.transform.localScale.y = 1.0 + 0.06 * Math.sin(node.ember.phase);
			if (touched.indexOf(node.entity) >= 0 || Actors.distance(node.entity, players.player) < PICKUP_DISTANCE) {
				GameState.data.embers += node.ember.value;
				Sfx.play(Sfx.PICKUP, 0.6, 0.95 + Math.random() * 0.1);
				node.entity.destroy();
			}
		}
	}
}
