package game.systems;

import components.PointLight2D;
import components.Shrine;
import components.Sprite;
import components.SpriteAnimator;
import components.Transform;
import evogine.Input;
import evogine.ecs.Ecs;
import evogine.ecs.Entity;
import evogine.ecs.System;
import game.Actors;
import game.Flow;
import game.GameState;
import game.Sfx;

/**
	Shrines take embers to light. A lit shrine glows, saves the game (the keeper comes back here)
	and counts toward the gates. Lighting the last shrine ends the game.
**/
class ShrineSystem extends System {
	static inline var REACH = 22.0;
	public static inline var END_SCENE = "game://scenes/end.scene.json";

	var endTimer = -1.0;

	override function added():Void {
		for (shrine in Shrine.all()) {
			if (GameState.isLit(shrine.id)) {
				show(shrine, false);
			} else {
				setGlow(shrine.entity, 0.0);
			}
		}
	}

	override function update(dt:Float):Void {
		if (endTimer >= 0) {
			endTimer -= dt;
			if (endTimer < 0) {
				Flow.goTo(END_SCENE, "start");
			}
			return;
		}
		var players = scene.get(PlayerSystem);
		if (players == null || !players.player.valid) {
			return;
		}
		var hud = scene.get(HudSystem);
		for (shrine in Shrine.all()) {
			if (shrine.lit || Actors.distance(shrine.entity, players.player) > REACH) {
				continue;
			}
			if (GameState.data.embers < shrine.cost) {
				if (hud != null) {
					hud.hint('THE SHRINE NEEDS ' + shrine.cost + ' EMBERS');
				}
				continue;
			}
			if (hud != null) {
				hud.hint('E: OFFER ' + shrine.cost + ' EMBERS');
			}
			if (Input.isPressed(PlayerSystem.INTERACT)) {
				GameState.data.embers -= shrine.cost;
				GameState.light(shrine.id);
				GameState.data.spawn = shrine.id;
				show(shrine, true);
				GameState.save();
				if (hud != null) {
					hud.toast(GameState.data.lit.length >= HudSystem.TOTAL_SHRINES ? "THE GROVE AWAKENS" : "SHRINE LIT", 2.0);
				}
				if (GameState.data.lit.length >= HudSystem.TOTAL_SHRINES) {
					endTimer = 2.5;
				}
			}
		}
	}

	function show(shrine:Shrine, celebrate:Bool):Void {
		shrine.lit = true;
		var animator = SpriteAnimator.of(shrine.entity);
		if (animator == null) {
			animator = SpriteAnimator.add(shrine.entity);
		}
		animator.animation = "ShrineLit";
		setGlow(shrine.entity, 1.4);
		if (celebrate) {
			Sfx.play(Sfx.SHRINE, 0.9);
			var position = Transform.on(shrine.entity).worldPosition;
			Actors.sprite("Burst", "burst_0", "Burst", position.x, position.y + 4, -0.5);
		}
	}

	function setGlow(shrine:Entity, intensity:Float):Void {
		for (entity in Ecs.query(PointLight2D.ID)) {
			if (entity == shrine || Ecs.parent(entity) == shrine) {
				PointLight2D.on(entity).intensity = intensity;
			}
		}
	}
}
