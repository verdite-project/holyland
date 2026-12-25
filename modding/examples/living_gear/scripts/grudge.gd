## Whoever takes it in hand does not get rid of it before it has killed three. How many it wants yet is in the save.
extends HolylandWeaponBehavior

const WANTS := 3


func on_put_on() -> void:
	if not save.has("wants"):
		save.wants = WANTS


func on_hit(hit: HolylandHit) -> void:
	if hit.killed and save.has("wants"):
		save.wants -= 1


func on_taken_off() -> void:
	if save.wants <= 0:
		save.erase("wants")
	elif player.equip(item):
		game.notice("Grudge wants %d more" % save.wants)
