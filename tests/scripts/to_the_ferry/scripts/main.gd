## tools/scripts_test.py, run "ferry": the player is put on the example's raft, rides over, and is put beside it so that it goes back
extends HolylandModBehavior

var _asked := false


func on_map_entered(map: int) -> void:
	if _asked:
		return
	_asked = true
	await game.wait(1.0)
	var raft: HolylandObject = game.objects().back()
	var stood := raft.position
	game.warp(map, stood + Vector3.UP * 1.5, player.heading)
	await game.wait(9.0)
	var off := player.position - raft.position
	game.log("test: over by %s, the player on it %s, hp %d of %d" % [raft.position - stood, absf(off.x) < 2.0 and absf(off.z) < 2.0 and off.y > 0.0, player.hp, player.max_hp])
	game.warp(map, stood + Vector3(4, 0, 2))
	await game.wait(9.0)
	game.log("test: back within %.1f m" % (raft.position - stood).length())
