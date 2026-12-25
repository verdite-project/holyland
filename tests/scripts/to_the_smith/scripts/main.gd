## tools/scripts_test.py: takes the player before the smith of modding/examples/old_smith, finds the hammer for him once he has
## asked for it, and says what changes; played by tests/scripts/old_smith.pad
extends HolylandModBehavior

const VILLAGE := 0
const HAMMER := "old_smith/hammer"

var _said := ""


func on_map_entered(map: int) -> void:
	if map != VILLAGE:
		game.warp(VILLAGE, Vector3(-43.0, 0.5, 82.7), 180.0)


func on_enemy_appeared(enemy: HolylandEnemy) -> void:
	if enemy.kind_name == "old_smith/smith":
		game.log("test: the smith is there, takes orders %s" % enemy.takes_orders)


func on_enemy_used(talk: HolylandTalk) -> void:
	game.log("test: used %s" % talk.enemy.kind_name)
	if not save.has("found"):
		save.found = true
		await game.wait(1.0) # (play goes on once he has asked)
		game.give(HAMMER)


func on_frame(_seconds: float) -> void:
	var now := "hammer %d, sword %d, gold %d" % [game.count_of(HAMMER), game.count_of(160), player.gold]
	if now != _said:
		_said = now
		game.log("test: %s" % now)
