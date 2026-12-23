## tools/scripts_test.py, "wearer": things put on and taken off, and ailments given and cured
extends HolylandModBehavior


func on_loaded() -> void:
	await game.wait(1.0)
	game.log("test: not carried %s, not worn %s" % [player.equip("wearer/cap"), player.take_off("wearer/cap")])
	for item: String in ["wearer/blade", "wearer/cap", "wearer/hood"]:
		game.give(item)
	game.log("test: on %s %s" % [player.equip("wearer/blade"), player.equip("wearer/cap")])
	await game.wait(0.2)
	player.equip("wearer/hood")
	await game.wait(0.2)
	game.log("test: wearing the hood %s, the cap %s, weapon %s" % [player.is_wearing("wearer/hood"), player.is_wearing("wearer/cap"), player.weapon()])
	game.log("test: off %s %s, weapon '%s'" % [player.take_off("wearer/blade"), player.take_off("wearer/hood"), player.weapon()])
	await game.wait(0.2)
	var hp := player.hp
	player.afflict(HolylandPlayer.Ailment.POISON, 20.0)
	player.afflict(HolylandPlayer.Ailment.SLOWNESS, 1.0)
	game.log("test: poison for %.0f s, slowness %d, curse %d" % [player.ailment_seconds(HolylandPlayer.Ailment.POISON),
			player.ailment(HolylandPlayer.Ailment.SLOWNESS), player.ailment(HolylandPlayer.Ailment.CURSE)])
	await game.wait(2.0)
	game.log("test: it hurt %s, %.0f s left, slowness is over %s" % [player.hp < hp, player.ailment_seconds(HolylandPlayer.Ailment.POISON),
			player.ailment(HolylandPlayer.Ailment.SLOWNESS) == 0])
	player.cure(HolylandPlayer.Ailment.POISON)
	hp = player.hp
	await game.wait(2.0)
	game.log("test: cured %s, hurts no more %s" % [player.ailment(HolylandPlayer.Ailment.POISON) == 0, player.hp >= hp])


func on_equipped(slot: HolylandPlayer.Slot, item: String, before: String) -> void:
	if slot in [HolylandPlayer.Slot.HELM, HolylandPlayer.Slot.WEAPON]:
		game.log("test: %s '%s' for '%s'" % [HolylandPlayer.Slot.find_key(slot).to_lower(), item, before])
