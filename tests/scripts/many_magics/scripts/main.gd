## tools/scripts_test.py: more magic than the disc leaves rows for, cast by a script and by a weapon at full strength; played by
## tests/scripts/many_magics.pad
extends HolylandModBehavior

const CEMETERY := 2
const LAST := "many_magics/spell_39"
const STAFF := "many_magics/staff"


func on_map_entered(map: int) -> void:
	if map != CEMETERY:
		game.enter(CEMETERY)
		return
	player.base_hp = 500
	player.hp = 500
	player.heading += 180.0 # (away from the door, which a blow bounces off)
	player.base_mp = 200
	player.mp = 200
	player.base_strength = 200
	player.base_magic = 200
	game.log("test: %s, launched %s, mp %d" % [game.magic_title(LAST), player.launch(LAST), player.mp])
	game.log("test: staff %s" % (game.give(STAFF) and player.equip(STAFF)))


func on_player_hurting(hit: HolylandHit) -> void:
	hit.damage = 0


func on_magic_cast(magic: String) -> void:
	game.log("test: cast %s, mp %d" % [magic, player.mp])
