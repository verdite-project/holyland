extends HolylandItemBehavior


func on_put_on() -> void:
	game.log("test: %s is put on, worn %s" % [item, is_worn])


func on_taken_off() -> void:
	game.log("test: %s is taken off, worn %s" % [item, is_worn])
