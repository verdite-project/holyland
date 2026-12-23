extends HolylandModBehavior


func on_loaded() -> void:
	if save.has("given"):
		return
	save.given = true
	for item: String in ["swift_boots", "patient_ring", "grudge"]:
		game.give("living_gear/" + item)
