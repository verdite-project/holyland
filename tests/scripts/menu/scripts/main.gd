## tools/scripts_test.py, run "menu": the buttons a menu of the mod's own is told, and that no time of the game goes by in it
extends HolylandModBehavior

var _frames := 0


func on_frame(_seconds: float) -> void:
	_frames += 1


func on_loaded() -> void:
	await game.wait(4.0)
	var stood_at := player.position
	_menu()
	game.log("test: a second menu gets '%s'" % await game.next_button()) # (at once: the first one waits)
	await game.wait(9.0)
	game.log("test: moved %.2f" % stood_at.distance_to(player.position))


func _menu() -> void:
	var before := _frames
	var pressed := PackedStringArray()
	while pressed.is_empty() or pressed[-1] not in ["accept", "back", ""]:
		pressed.append(await game.next_button())
	game.log("test: pressed %s, frames %d" % [" ".join(pressed), _frames - before])
	await game.wait(0.5)
	game.log("test: goes on %s" % (_frames - before > 5))
