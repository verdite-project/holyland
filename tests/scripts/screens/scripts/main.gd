## tools/scripts_test.py, run "screens": the mod's red picture over all of the screen, then over the left half of it, then gone. The
## pictures of the game at those times show it.
extends HolylandModBehavior


func on_loaded() -> void:
	game.show_hud(false)
	await game.wait(4.0)
	game.log("test: no such file %s" % show_picture("whole", "none.png"))
	game.log("test: shown %s" % show_picture("whole", "red.png", Vector2(0.5, 0.5), 1.0))
	await game.wait(3.0)
	show_picture("whole", "red.png", Vector2(0.5, 0.5), 1.0, 0.5)
	await game.wait(3.0)
	hide_picture("whole")
	game.show_hud(true)
	game.log("test: hidden")
