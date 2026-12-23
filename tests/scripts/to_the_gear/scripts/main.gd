## tools/scripts_test.py, "living_gear": puts the example's things on and off again
extends HolylandModBehavior


func on_loaded() -> void:
	await game.wait(1.0)
	for item: String in ["swift_boots", "patient_ring", "grudge"]:
		player.equip("living_gear/" + item)
	player.afflict(HolylandPlayer.Ailment.CURSE, 100.0)
	await game.wait(0.2)
	game.log("test: pace %.1f, the curse lasts %.0f s" % [player.pace, player.ailment_seconds(HolylandPlayer.Ailment.CURSE)])
	for item: String in ["swift_boots", "patient_ring", "grudge"]:
		player.take_off("living_gear/" + item)
	await game.wait(0.2)
	game.log("test: pace %.1f, ring %s, still in hand '%s'" % [player.pace, player.is_wearing("living_gear/patient_ring"), player.weapon()])
