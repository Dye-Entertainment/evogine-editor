import evogine.HotReload;
import game.Flow;

class Main {
	static function main() {
		js.Syntax.code("globalThis.game = {update: {0}}", update);
		HotReload.onSave(() -> Flow.saveForReload());
		HotReload.onRestore(state -> Flow.restoreAfterReload(state));
	}

	static function update(dt:Float):Void {
		Flow.update(dt);
	}
}
