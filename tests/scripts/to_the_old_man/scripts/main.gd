## tools/scripts_test.py: takes the player before the old man of modding/examples/errand, and kills for him; played by
## tests/scripts/errand.pad
extends HolylandModBehavior

const VILLAGE := 0
const OLD_MAN := 107


func on_map_entered(map: int) -> void:
	if map != VILLAGE:
		game.warp(VILLAGE, Vector3(-43.0, 0.5, 82.4))


func on_item_picked_up(item: String) -> void:
	game.log("test: picked up %s" % item)


func on_frame(_seconds: float) -> void:
	if game.count_of(6) == 0 or save.has("done"):
		return
	save.done = true
	game.log("test: took the errand, gold %d" % player.gold)
	await game.wait(1.0)
	for enemy in game.enemies():
		if enemy.kind != OLD_MAN:
			enemy.hurt(enemy.hp)
	await game.wait(5.0)
	game.log("test: paid %d" % player.gold)
