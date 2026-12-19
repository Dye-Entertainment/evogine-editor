package game.systems;

import components.Label;
import components.Name;
import components.Sprite;
import components.Transform;
import evogine.ecs.Entity;
import evogine.ecs.System;
import game.Actors;

/**
	Draws every Label as a row of glyph sprites from the font atlas, children of the label's
	entity. Rebuilds a label when its text, scale, colour or alignment changes.
**/
class LabelSystem extends System {
	static inline var GLYPH_WIDTH = 5.0;
	static inline var GLYPH_HEIGHT = 7.0;
	static final NAMES = [
		"." => "dot", "!" => "bang", ":" => "colon", "-" => "dash", "/" => "slash", "x" => "times",
		"?" => "question", ">" => "arrow", "'" => "quote", "," => "comma"
	];

	var rendered = new Map<Int, {key:String, glyphs:Array<Entity>}>();

	override function update(dt:Float):Void {
		var seen = new Map<Int, Bool>();
		for (label in Label.all()) {
			var entity = label.entity;
			seen.set(entity, true);
			var key = label.text + "|" + label.scale + "|" + label.spacing + "|" + label.align + "|" + label.color.x + ","
				+ label.color.y + "," + label.color.z + "," + label.color.w + "|" + label.unlit;
			var current = rendered.get(entity);
			if (current != null && current.key == key) {
				continue;
			}
			rendered.set(entity, {key: key, glyphs: build(label, current == null ? [] : current.glyphs)});
		}
		for (entity in [for (key in rendered.keys()) key]) {
			if (!seen.exists(entity)) {
				rendered.remove(entity);
			}
		}
	}

	override function removed():Void {
		rendered.clear();
	}

	/** The width of a text in world units at a scale and spacing **/
	public static function measure(text:String, scale:Float, spacing:Float):Float {
		return text.length == 0 ? 0 : (text.length * (GLYPH_WIDTH + spacing) - spacing) * scale;
	}

	/** Lays the text out on the label's glyph entities, reusing the old ones and destroying the rest **/
	function build(label:Label, old:Array<Entity>):Array<Entity> {
		var text = label.text;
		var scale = label.scale <= 0 ? 1.0 : label.scale;
		var width = measure(text, scale, label.spacing);
		var start = label.align == 1 ? -width / 2 : (label.align == 2 ? -width : 0.0);
		var glyphs = [];
		for (i in 0...text.length) {
			var character = text.charAt(i);
			if (character == " ") {
				continue;
			}
			if (character != "x") {
				character = character.toUpperCase();
			}
			var name = NAMES.exists(character) ? NAMES.get(character) : character;
			var reused = glyphs.length < old.length && old[glyphs.length].valid;
			var glyph = reused ? old[glyphs.length] : Entity.create();
			var transform = reused ? Transform.on(glyph) : Transform.add(glyph);
			if (!reused) {
				Name.add(glyph).name = "Glyph";
			}
			transform.localPosition.x = start + (i * (GLYPH_WIDTH + label.spacing) + GLYPH_WIDTH / 2) * scale;
			transform.localPosition.y = 0;
			transform.localPosition.z = -0.01;
			var sprite = reused ? Sprite.on(glyph) : Sprite.add(glyph);
			sprite.atlas = Actors.FONT;
			sprite.sprite = "glyph_" + name;
			sprite.pixelsPerUnit = 1.0 / scale;
			sprite.tint.x = label.color.x;
			sprite.tint.y = label.color.y;
			sprite.tint.z = label.color.z;
			sprite.tint.w = label.color.w;
			sprite.unlit = label.unlit;
			if (!reused) {
				glyph.parent = label.entity;
			}
			glyphs.push(glyph);
		}
		for (i in glyphs.length...old.length) {
			old[i].destroy();
		}
		return glyphs;
	}
}
