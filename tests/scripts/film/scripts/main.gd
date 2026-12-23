## tools/scripts_test.py: a film in the village: the player stands still in it although tests/scripts/film.pad has them walk, and walks after it
extends HolylandModBehavior

const VILLAGE := 0
const START := Vector3(-43.0, 0.5, 82.7)


func on_map_entered(map: int) -> void:
	if map != VILLAGE:
		game.warp(VILLAGE, START, 180.0)
		return
	await game.wait(0.5)
	game.film(START + Vector3(3.0, 3.0, 3.0), START + Vector3(0.0, 1.0, 0.0))
	var stood := player.position
	await game.wait(1.0)
	game.film(START + Vector3(-3.0, 2.0, 3.0), START + Vector3(0.0, 1.0, 0.0), 2.0)
	await game.wait(3.0)
	game.log("test: filming %s, moved %.2f" % [game.is_filming(), player.position.distance_to(stood)])
	game.end_film()
	await game.wait(1.0)
	game.log("test: filming %s, walked %s" % [game.is_filming(), player.position.distance_to(stood) > 1.0])
