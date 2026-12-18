package game.systems;

import evogine.World2D;
import evogine.ecs.Entity;
import evogine.ecs.System;

/**
	Reads the physics contacts once a frame so every system sees the same list. Lists it first in
	a scene's systems.
**/
class ContactSystem extends System {
	public var began(default, null):Array<Contact2D> = [];

	override function update(dt:Float):Void {
		began = [for (contact in World2D.contacts()) if (contact.phase == Begin) contact];
	}

	/** The other entity of each contact that began this frame between `entity` and anything **/
	public function touching(entity:Entity):Array<Entity> {
		var found = [];
		for (contact in began) {
			if (contact.a == entity) {
				found.push(contact.b);
			} else if (contact.b == entity) {
				found.push(contact.a);
			}
		}
		return found;
	}
}
