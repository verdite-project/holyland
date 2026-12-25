## tools/scripts_test.py, run "mover": two barrels of the cemetery's are moved, with the player on one, turned, resized, hidden and broken
extends HolylandModBehavior

const CEMETERY := 2
const BARREL := 66
const OTHER := 65
const STONE := 22

var _on_map := false


func on_map_entered(map: int) -> void:
	if map != CEMETERY:
		game.enter(CEMETERY)
		return
	if _on_map:
		return
	_on_map = true
	await game.wait(1.0)
	var barrel := game.object(BARREL)
	var stood := barrel.position
	game.warp(CEMETERY, stood + Vector3.UP * 3.0)
	await game.wait(3.0)
	game.log("test: on it %s %s" % [player.position - barrel.position, player.on_ground])
	var before := player.position - barrel.position
	await barrel.move_to(stood + Vector3(1, 2, 0), 2.0)
	await game.wait(0.2)
	game.log("test: up %.1f m, the player off by %.2f m" % [barrel.position.y - stood.y, (player.position - barrel.position - before).length()])
	await barrel.move_to(barrel.position, 1.0, Vector3(0, 90, 0))
	game.log("test: turned %.0f" % barrel.rotation_degrees.y)

	barrel.scale = Vector3(2, 2, 2)
	barrel.tint(Color(1.5, 0.5, 0.5, 0.5))
	game.log("test: twice as large %s" % barrel.scale)
	barrel.shown = false
	await game.wait(1.0)
	game.log("test: hidden %s, the player fell %s" % [not barrel.shown, player.position.y < stood.y + 1.0])
	barrel.shown = true
	barrel.rotation_degrees = Vector3(10, -200, 0)
	await game.wait(0.1)
	game.log("test: again %s, turned %.0f %.0f" % [barrel.shown, barrel.rotation_degrees.x, barrel.rotation_degrees.y])
	var other := game.object(OTHER)
	game.log("test: motion %s, none of number 8 %s" % [other.play(0, true), not other.play(8)])
	await game.wait(1.0)
	game.log("test: plays on %s" % other.is_playing())
	other.let_go()
	await game.wait(0.1)
	game.log("test: let go %s, broken %s" % [not other.is_playing(), other.shatter()])
	await game.wait(3.0)
	game.log("test: gone %s, a stone does not break %s" % [not other.shown, not game.object(STONE).shatter()])
