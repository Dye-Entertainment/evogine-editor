package game;

import components.Name;
import components.SpawnPoint;
import components.Sprite;
import components.SpriteAnimator;
import components.Transform;
import evogine.ecs.Entity;
import evogine.ecs.Prefab;

class Actors {
	public static inline var ATLAS = "game://sprites/grove.json";
	public static inline var FONT = "game://sprites/font.json";

	public static function first(name:String):Entity {
		for (component in Name.all()) {
			if (component.name == name) {
				return component.entity;
			}
		}
		return Entity.NONE;
	}

	public static function spawnPoint(id:String):Entity {
		for (point in SpawnPoint.all()) {
			if (point.id == id) {
				return point.entity;
			}
		}
		// A level started on its own (say from the editor) has no matching point: use its first one
		for (point in SpawnPoint.all()) {
			return point.entity;
		}
		return Entity.NONE;
	}

	/** A sprite entity from the game atlas; animation empty for a still sprite **/
	public static function sprite(name:String, spriteName:String, animation:String, x:Float, y:Float, z:Float):Entity {
		var entity = Entity.create();
		Name.add(entity).name = name;
		var transform = Transform.add(entity);
		transform.localPosition.x = x;
		transform.localPosition.y = y;
		transform.localPosition.z = z;
		var sprite = Sprite.add(entity);
		sprite.atlas = ATLAS;
		sprite.sprite = spriteName;
		if (animation != "") {
			SpriteAnimator.add(entity).animation = animation;
		}
		return entity;
	}

	/** A copy of a prefab saved in the editor (game://prefabs/<name>.prefab.json), its root moved to x, y **/
	public static function spawn(prefab:String, x:Float, y:Float):Entity {
		var entity = Prefab.spawn('game://prefabs/$prefab.prefab.json');
		var transform = Transform.of(entity);
		if (transform != null) {
			transform.localPosition.x = x;
			transform.localPosition.y = y;
		}
		return entity;
	}

	public static inline function distance(a:Entity, b:Entity):Float {
		var pa = Transform.on(a).worldPosition;
		var pb = Transform.on(b).worldPosition;
		return Math.sqrt((pa.x - pb.x) * (pa.x - pb.x) + (pa.y - pb.y) * (pa.y - pb.y));
	}
}
