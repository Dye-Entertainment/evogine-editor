package game.systems;

import components.Name;
import components.SpriteAnimator;
import evogine.ecs.System;

/** Removes one-shot effects (entities named Burst) once their animation finished **/
class FxSystem extends System {
	override function update(dt:Float):Void {
		for (name in Name.all()) {
			if (name.name != "Burst") {
				continue;
			}
			var animator = SpriteAnimator.of(name.entity);
			if (animator == null || animator.finished) {
				name.entity.destroy();
			}
		}
	}
}
