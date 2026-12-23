## tools/scripts_test.py: what a script reads and sets, and a talk with choices, played by tests/scripts/talk.pad
extends HolylandModBehavior

const LONG_TALK := "The old man looks at you for a long time. The wind has a voice here, and it does not like strangers. \
Those who listen to it for too long forget the way back, and then their own name, and in the end that there was ever \
anybody to have one at all.\nWill you go on?"


func on_loaded() -> void:
	game.log("test: loaded")


func on_map_entered(_map: int) -> void:
	await game.wait(1.0)
	_settings()
	_items()
	_player()
	_world()
	_talk()


func _settings() -> void:
	_check("setting", setting("many") == 3)
	set_setting("many", 40)
	_check("setting kept to its most", setting("many") == 9)
	_check("key", key_bound("wave") == "B" and not key_held("wave"))


func _items() -> void:
	_check("give", game.give(6, 2) and game.count_of(6) == 2)
	_check("take", game.take(6) and not game.take(6, 99) and game.count_of(6) == 1)
	_check("titles", game.item_title(6) != "" and game.magic_title(1) != "")
	_check("equip what is not carried", not player.equip(160))
	_check("use what is not carried", not player.use(7))
	_check("pick what is not learned", not player.hold_magic(1) and player.magic_in_hand() == 0)


func _player() -> void:
	player.base_strength = 77
	_check("strength", player.base_strength == 77 and player.strength >= 77)
	player.gold = 1234
	_check("gold", player.gold == 1234)
	var before := player.level
	player.gain_experience(5000)
	_check("levels", player.level > before)
	_check("teach", player.teach(4) and player.magic_level(4) >= 1 and player.magic_level(7) == 0)
	player.heading = 90.0
	_check("heading", absf(player.heading - 90.0) < 0.1)


func _world() -> void:
	game.set_story_flag(60, 5)
	game.set_map_flag(63, 2)
	_check("story", game.story_flag(60) == 5 and game.map_flag(63) == 2)
	show_text("timer", "Time: 12", Vector2(1, 0))
	game.play_sound(3)
	_check("music", game.play_music(1) and not game.play_music(900))
	_check("no such script", not game.run_script(9999))


func _talk() -> void:
	_check("the third choice", await game.choose(LONG_TALK, ["Yes", "No", "Tell me of the wind", "Who are you?", "I have forgotten"]) == 2)
	await game.say("Then go.")
	game.log("test: said")


func _check(what: String, is_so: bool) -> void:
	game.log("%s: %s" % ["ok" if is_so else "FAILED", what])
