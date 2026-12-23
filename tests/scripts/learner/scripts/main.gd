## tools/scripts_test.py: magic of a mod's learned, held, cast from the hand and forgotten; played by tests/scripts/learned.pad
extends HolylandModBehavior

const EMBER := "learner/ember"
const MENDING := "learner/mending"


func on_map_entered(_map: int) -> void:
	player.base_mp = 100
	player.mp = 100
	game.log("test: unlearned %d, held %s" % [player.magic_level(EMBER), player.hold_magic(EMBER)])
	game.log("test: taught %s %s, level %d" % [player.teach(EMBER), player.teach(MENDING), player.magic_level(EMBER)])
	game.log("test: held %s, one for the menu %s" % [player.hold_magic(EMBER), player.hold_magic(MENDING)])


func on_magic_cast(magic: String) -> void:
	game.log("test: cast %s, mp %d" % [magic, player.mp])
	if save.get("casts", 0) == 1:
		game.log("test: forgotten %s, held %d, one of the game's %s" % [player.forget(EMBER), player.magic_in_hand(), player.forget(1)])
	save.casts = save.get("casts", 0) + 1
