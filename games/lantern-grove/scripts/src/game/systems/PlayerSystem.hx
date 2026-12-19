package game.systems;

import components.CameraController;
import components.Player;
import components.PointLight2D;
import components.Sprite;
import components.SpriteAnimator;
import components.Transform;
import components.Gate;
import components.Shrine;
import evogine.Body2D;
import evogine.Engine;
import evogine.Input;
import evogine.Log;
import evogine.World2D;
import evogine.ecs.Entity;
import evogine.ecs.System;
import game.Actors;
import game.Flow;
import game.GameState;
import game.Sfx;

/**
	The keeper: walks with the move action (physics body velocity), flares the lantern with the
	burst action to stun wisps nearby, and takes damage from WispSystem through hurt().
**/
class PlayerSystem extends System {
	public static inline var MOVE = "move";
	public static inline var BURST = "burst";
	public static inline var INTERACT = "interact";

	static inline var MOVE_BINDINGS = "key:A:x:-1,key:D:x:1,key:S:y:-1,key:W:y:1,"
		+ "key:Left:x:-1,key:Right:x:1,key:Down:y:-1,key:Up:y:1,"
		+ "gamepad:DpadLeft:x:-1,gamepad:DpadRight:x:1,gamepad:DpadBottom:y:-1,gamepad:DpadTop:y:1,"
		+ "gamepad_axis:LeftHorizontal:x:1,gamepad_axis:LeftVertical:y:-1";
	static inline var BURST_COOLDOWN = 0.9;
	static inline var INVULNERABLE_SECONDS = 1.2;

	public var player(default, null):Entity = Entity.NONE;

	var lantern:Entity = Entity.NONE;
	var time = 0.0;
	var dead = false;
	var deathTimer = 0.0;

	/** Development shortcuts, on when the game runs with LG_CHEATS=1: F5 goes to the next unlit shrine with embers to light it, F6 to an open gate **/
	static final CHEATS = Engine.getEnv("LG_CHEATS") == "1";

	public static function setUpInput():Void {
		if (CHEATS && !Input.hasAction("cheat_shrine")) {
			Input.addAction("cheat_shrine", Button, "key:F5");
			Input.addAction("cheat_gate", Button, "key:F6");
		}
		if (!Input.hasAction(MOVE)) {
			Input.addAction(MOVE, Axis2D, MOVE_BINDINGS);
		}
		if (!Input.hasAction(BURST)) {
			Input.addAction(BURST, Button, "key:Space,key:J,gamepad:SouthButton");
		}
		if (!Input.hasAction(INTERACT)) {
			Input.addAction(INTERACT, Button, "key:E,key:Enter,key:K,gamepad:WestButton");
		}
	}

	override function added():Void {
		setUpInput();
		var players = Player.all();
		if (players.length == 0) {
			Log.error("PlayerSystem: the scene has no entity with a Player component");
			return;
		}
		player = players[0].entity;
		lantern = Actors.first("Lantern");
		var stats = Player.on(player);
		if (!scene.resumed) {
			stats.maxHealth = GameState.data.maxHealth;
			stats.health = GameState.data.health > 0 ? GameState.data.health : GameState.data.maxHealth;
			var spawn = Actors.spawnPoint(GameState.data.spawn);
			if (spawn != Entity.NONE) {
				var from = Transform.on(spawn).localPosition;
				var to = Transform.on(player).localPosition;
				to.x = from.x;
				to.y = from.y;
				Body2D.teleport(player, from.x, from.y, 0);
			}
		}
		for (camera in CameraController.all()) {
			camera.target = player;
		}
	}

	override function update(dt:Float):Void {
		if (player == Entity.NONE || !player.valid) {
			return;
		}
		time += dt;
		var stats = Player.on(player);
		if (dead) {
			Body2D.setLinearVelocity(player, 0, 0);
			deathTimer -= dt;
			if (deathTimer <= 0) {
				// Back to the last shrine (the save) or the start of the scene
				if (!GameState.load()) {
					GameState.data.health = GameState.data.maxHealth;
				}
				GameState.data.health = GameState.data.maxHealth;
				Flow.goTo(GameState.data.scene, GameState.data.spawn);
			}
			return;
		}

		if (CHEATS) {
			cheat();
		}

		var x = Input.axisX(MOVE);
		var y = Input.axisY(MOVE);
		var length = Math.sqrt(x * x + y * y);
		if (length > 1) {
			x /= length;
			y /= length;
		}
		Body2D.setLinearVelocity(player, x * stats.speed, y * stats.speed);

		var sprite = Sprite.on(player);
		if (x != 0) {
			sprite.flipX = x < 0;
		}
		var animator = SpriteAnimator.on(player);
		var animation = stats.invulnerable > 0 ? "Hurt" : (x != 0 || y != 0 ? "Walk" : "Idle");
		if (animator.animation != animation) {
			animator.animation = animation;
		}

		if (stats.invulnerable > 0) {
			stats.invulnerable = Math.max(0, stats.invulnerable - dt);
			sprite.tint.w = Math.sin(time * 40) > 0 ? 1.0 : 0.35;
		} else {
			sprite.tint.w = 1.0;
		}

		stats.burstCooldown = Math.max(0, stats.burstCooldown - dt);
		if (Input.isPressed(BURST) && stats.burstCooldown <= 0) {
			burst(stats);
		}

		if (lantern != Entity.NONE && lantern.valid) {
			var light = PointLight2D.of(lantern);
			if (light != null) {
				var flare = stats.burstCooldown > BURST_COOLDOWN - 0.25 ? 1.6 : 1.0;
				light.intensity = flare * (1.15 + 0.08 * Math.sin(time * 9) + 0.05 * Math.sin(time * 23));
			}
		}
	}

	function burst(stats:Player):Void {
		stats.burstCooldown = BURST_COOLDOWN;
		var position = Transform.on(player).worldPosition;
		Actors.spawn("Burst", position.x, position.y);
		Sfx.play(Sfx.BURST, 0.8);
		var wisps = scene.get(WispSystem);
		for (entity in World2D.overlapCircle(position.x, position.y, stats.burstRadius)) {
			if (wisps != null) {
				wisps.hit(entity, position.x, position.y);
			}
		}
	}

	public function hurt(damage:Int, fromX:Float, fromY:Float):Void {
		var stats = Player.of(player);
		if (stats == null || stats.invulnerable > 0 || dead) {
			return;
		}
		stats.health -= damage;
		GameState.data.health = stats.health;
		stats.invulnerable = INVULNERABLE_SECONDS;
		Sfx.play(Sfx.HURT, 0.9);
		for (camera in CameraController.all()) {
			camera.shake = 0.6;
		}
		if (stats.health <= 0) {
			dead = true;
			deathTimer = 1.5;
			var hud = scene.get(HudSystem);
			if (hud != null) {
				hud.toast("THE LIGHT FADES...", 1.5);
			}
		}
	}

	function cheat():Void {
		var target:Null<Entity> = null;
		if (Input.isPressed("cheat_shrine")) {
			for (shrine in Shrine.all()) {
				if (!shrine.lit) {
					target = shrine.entity;
					GameState.data.embers = Std.int(Math.max(GameState.data.embers, shrine.cost));
					break;
				}
			}
		}
		if (Input.isPressed("cheat_gate")) {
			for (gate in Gate.all()) {
				if (gate.open) {
					target = gate.entity;
					break;
				}
			}
		}
		if (target != null) {
			var position = Transform.on(target).worldPosition;
			Body2D.teleport(player, position.x, position.y - 14, 0);
		}
	}

	override function render():Void {}
}
