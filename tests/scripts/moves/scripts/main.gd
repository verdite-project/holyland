## tools/scripts_test.py, "moves": how far the player gets by walking, pushed and leaping, on the open ground of the village
extends HolylandModBehavior

const VILLAGE := 0
const PLACE := Vector3(-43.0, 0.5, 82.7)


func on_loaded() -> void:
	game.log("test: pace %.2f" % player.pace)


func on_map_entered(map: int) -> void:
	if map != VILLAGE:
		game.warp(VILLAGE, PLACE, 180.0)
		return
	await game.wait(1.0)
	game.log("test: on the ground %s, looks %s" % [player.on_ground, player.forward().snapped(Vector3.ONE * 0.01)])
	var walked := await _walked(1.0)
	var ran := await _walked(2.0)
	player.pace = 0.0
	await game.wait(0.5)
	game.log("test: walked %.2f, at twice the pace %.2f, ratio %.1f" % [walked, ran, ran / walked])
	var from := player.position
	player.push(Vector3(0.0, 0.0, 9.0))
	await game.wait(0.5)
	game.log("test: pushed %.2f" % (player.position - from).length())
	from = player.position
	player.push(Vector3(0.0, 9.0, 0.0))
	var highest := 0.0
	var in_air := false
	for i in 20:
		await game.wait(0.05)
		highest = maxf(highest, player.position.y - from.y)
		in_air = in_air or not player.on_ground
	game.log("test: leapt %.2f, in the air %s, down again %s, moved %.2f" % [highest, in_air, player.on_ground, (player.position - from).length()])


# The button that walks ahead is held all the time
func _walked(pace: float) -> float:
	player.pace = pace
	await game.wait(0.5)
	var from := player.position
	await game.wait(0.5)
	return (player.position - from).length()
