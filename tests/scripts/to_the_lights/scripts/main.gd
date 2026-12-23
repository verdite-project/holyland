## tools/scripts_test.py: casts the spells of modding/examples/strange_lights in the cemetery and shows its other effect
extends HolylandModBehavior

const CEMETERY := 2
const ROD := "strange_lights/lantern_rod"


func on_map_entered(map: int) -> void:
	if map != CEMETERY:
		game.enter(CEMETERY)
		return
	player.base_hp = 500
	player.hp = 500
	player.heading += 180.0 # (away from the door)
	game.log("test: rod %s, %s" % [game.count_of(ROD), game.magic_title("strange_lights/cold_fire")])
	await game.wait(3.0)
	game.log("test: fire %s" % player.launch("strange_lights/cold_fire"))
	await game.wait(2.0)
	game.log("test: star %s" % player.launch("strange_lights/falling_star"))
	await game.wait(3.0)
	game.log("test: the game's %s" % player.launch(1))
	await game.wait(2.0)
	var ahead := player.position + player.forward() * 4.0 + Vector3.UP
	game.log("test: soul %s" % game.show_effect("strange_lights/soul", ahead, Vector3.UP))


func on_player_hurting(hit: HolylandHit) -> void:
	hit.damage = 0
