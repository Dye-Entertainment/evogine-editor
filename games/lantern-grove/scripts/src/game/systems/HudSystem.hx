package game.systems;

import components.CameraController;
import components.Label;
import components.Name;
import components.Sprite;
import components.SceneInfo;
import components.Transform;
import evogine.ecs.Entity;
import evogine.ecs.System;
import game.Actors;
import game.GameState;

/**
	The heads-up display, attached to the camera: hearts, the ember count, lit shrines, a hint line
	for the thing in reach and short messages (toast).
**/
class HudSystem extends System {
	public static inline var TOTAL_SHRINES = 3;

	var root:Entity = Entity.NONE;
	var hearts:Array<Entity> = [];
	var emberLabel:Entity = Entity.NONE;
	var shrineLabel:Entity = Entity.NONE;
	var hintLabel:Entity = Entity.NONE;
	var toastLabel:Entity = Entity.NONE;
	var toastTime = 0.0;
	var hintText = "";

	override function added():Void {
		var cameras = CameraController.all();
		if (cameras.length == 0) {
			return;
		}
		root = Entity.create();
		Name.add(root).name = "Hud";
		Transform.add(root).localPosition.z = 1.0;
		root.parent = cameras[0].entity;
		var icon = Actors.sprite("HudEmber", "ember_icon", "", -120, 88, 0);
		Sprite.on(icon).unlit = true;
		icon.parent = root;
		emberLabel = label("HudEmbers", -112, 88, 0, 1, [1, 0.85, 0.5, 1]);
		shrineLabel = label("HudShrines", 124, 100, 2, 1, [0.9, 0.9, 1, 1]);
		hintLabel = label("HudHint", 0, -92, 1, 1, [1, 1, 1, 1]);
		toastLabel = label("HudToast", 0, 40, 1, 2, [1, 0.9, 0.6, 1]);
		for (info in (scene.resumed ? [] : SceneInfo.all())) {
			if (info.title != "") {
				toast(info.title, 2.5);
			}
		}
	}

	function label(name:String, x:Float, y:Float, align:Int, scale:Float, color:Array<Float>):Entity {
		var entity = Entity.create();
		Name.add(entity).name = name;
		var transform = Transform.add(entity);
		transform.localPosition.x = x;
		transform.localPosition.y = y;
		var text = Label.add(entity);
		text.unlit = true;
		text.align = align;
		text.scale = scale;
		text.color.x = color[0];
		text.color.y = color[1];
		text.color.z = color[2];
		text.color.w = color[3];
		entity.parent = root;
		return entity;
	}

	public function toast(text:String, seconds:Float):Void {
		if (toastLabel.valid) {
			Label.on(toastLabel).text = text;
			toastTime = seconds;
		}
	}

	/** Shows a hint for this frame (the last call in a frame wins) **/
	public function hint(text:String):Void {
		hintText = text;
	}

	override function update(dt:Float):Void {
		if (root == Entity.NONE || !root.valid) {
			return;
		}
		var players = scene.get(PlayerSystem);
		var stats = players == null || !players.player.valid ? null : components.Player.of(players.player);
		var health = stats == null ? GameState.data.health : stats.health;
		var maxHealth = stats == null ? GameState.data.maxHealth : stats.maxHealth;
		while (hearts.length < maxHealth) {
			var heart = Actors.sprite("HudHeart", "heart_full", "", -122 + hearts.length * 10, 102, 0);
			Sprite.on(heart).unlit = true;
			heart.parent = root;
			hearts.push(heart);
		}
		for (i in 0...hearts.length) {
			Sprite.on(hearts[i]).sprite = i < health ? "heart_full" : "heart_empty";
		}
		Label.on(emberLabel).text = "x " + GameState.data.embers;
		Label.on(shrineLabel).text = "SHRINES " + GameState.data.lit.length + "/" + TOTAL_SHRINES;
		if (toastTime > 0) {
			toastTime -= dt;
			if (toastTime <= 0) {
				Label.on(toastLabel).text = "";
			}
		}
	}

	override function render():Void {
		if (hintLabel != Entity.NONE && hintLabel.valid) {
			var label = Label.on(hintLabel);
			if (label.text != hintText) {
				label.text = hintText;
			}
		}
		hintText = "";
	}
}
