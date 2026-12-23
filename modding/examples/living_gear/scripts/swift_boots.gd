extends HolylandWornBehavior


func on_put_on() -> void:
	player.pace = 1.5


func on_taken_off() -> void:
	player.pace = 1.0
