## tools/scripts_test.py, "titled": the game ends a second after it begins, and the title comes back
extends HolylandModBehavior


func on_map_entered(_map: int) -> void:
	await game.wait(1.0)
	game.log("test: the end")
	game.play_ending()
