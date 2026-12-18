package game.systems;

import components.Ember;
import components.Name;
import components.Sprite;
import components.SpriteAnimator;
import components.Transform;
import components.Wisp;
import evogine.Body2D;
import evogine.ecs.Entity;
import evogine.ecs.Node;
import evogine.ecs.System;
import game.Actors;
import game.Sfx;

class WispNode implements Node {
	var transform:Transform;
	var wisp:Wisp;
}

/** Shadow wisps: drift around their home, chase the keeper when close, and fade when burst twice **/
class WispSystem extends System {
	static inline var TOUCH_DISTANCE = 15.0;
	static inline var STUN_SECONDS = 0.8;
	static inline var KNOCKBACK = 120.0;

	var time = 0.0;

	override function added():Void {
		for (node in WispNode.all()) {
			if (node.wisp.home.x == 0 && node.wisp.home.y == 0) {
				node.wisp.home.x = node.transform.localPosition.x;
				node.wisp.home.y = node.transform.localPosition.y;
			}
			node.wisp.wander = Math.random() * 10;
		}
	}

	override function update(dt:Float):Void {
		time += dt;
		var players = scene.get(PlayerSystem);
		var player = players == null ? Entity.NONE : players.player;
		var target = player != Entity.NONE && player.valid ? Transform.on(player).worldPosition : null;
		for (node in WispNode.all()) {
			var wisp = node.wisp;
			var position = node.transform.worldPosition;
			var animator = SpriteAnimator.of(node.entity);
			if (wisp.stun > 0) {
				wisp.stun -= dt;
				if (animator != null && animator.animation != "WispHit") {
					animator.animation = "WispHit";
				}
				continue;
			}
			if (animator != null && animator.animation != "Wisp") {
				animator.animation = "Wisp";
			}
			var vx = 0.0, vy = 0.0;
			var dx = target == null ? 0.0 : target.x - position.x;
			var dy = target == null ? 0.0 : target.y - position.y;
			var distance = Math.sqrt(dx * dx + dy * dy);
			if (target != null && distance < wisp.aggroRadius) {
				if (distance > 0.001) {
					vx = dx / distance * wisp.speed;
					vy = dy / distance * wisp.speed;
				}
				if (distance < TOUCH_DISTANCE) {
					players.hurt(wisp.damage, position.x, position.y);
				}
			} else {
				wisp.wander += dt;
				var gx = wisp.home.x + Math.cos(wisp.wander * 0.7) * 18 - position.x;
				var gy = wisp.home.y + Math.sin(wisp.wander * 1.1) * 12 - position.y;
				vx = gx * 1.2;
				vy = gy * 1.2;
			}
			Body2D.setLinearVelocity(node.entity, vx, vy);
			var sprite = Sprite.of(node.entity);
			if (sprite != null) {
				sprite.flipX = vx < 0;
				sprite.tint.w = 0.85 + 0.15 * Math.sin(time * 5 + wisp.wander);
			}
		}
	}

	/** A lantern burst at (x, y) reached this entity: stun it, push it away, fade it at 0 health **/
	public function hit(entity:Entity, x:Float, y:Float):Void {
		var wisp = Wisp.of(entity);
		if (wisp == null || wisp.stun > 0) {
			return;
		}
		wisp.health -= 1;
		wisp.stun = STUN_SECONDS;
		var position = Transform.on(entity).worldPosition;
		var dx = position.x - x, dy = position.y - y;
		var length = Math.max(0.001, Math.sqrt(dx * dx + dy * dy));
		Body2D.setLinearVelocity(entity, dx / length * KNOCKBACK, dy / length * KNOCKBACK);
		Sfx.play(Sfx.WISP, 0.7, 0.9 + Math.random() * 0.2);
		if (wisp.health <= 0) {
			var ember = Actors.sprite("Ember", "ember_0", "Ember", position.x, position.y, -0.2);
			Ember.add(ember).value = 1;
			entity.destroy();
		}
	}
}
