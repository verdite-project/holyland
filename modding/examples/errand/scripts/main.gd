## The old man of the Village Ruins has an errand. How far it has come is in `save`, so it is kept with the player's saves.
extends HolylandModBehavior

const OLD_MAN := 107 # his kind of creature, as Verdot's Inspector shows it
const HERB := 6
const PAY := 300


func on_loaded() -> void:
	_show_count()


func on_enemy_used(talk: HolylandTalk) -> void:
	if talk.enemy.kind != OLD_MAN or save.get("paid", false):
		return # the game's own words
	talk.game_talks = false
	if not save.has("killed"):
		await _ask()
	elif save.killed < setting("wanted"):
		await game.say("There are more of them. I still hear them at night.")
	else:
		await _pay()


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	if enemy.kind == OLD_MAN:
		save.paid = true # nobody is left to pay
	elif save.has("killed"):
		save.killed += 1
	_show_count()


func _ask() -> void:
	var taken := await game.choose("Monsters took this village. Will you kill %d of them for me?" % setting("wanted"), ["I will", "Not now"])
	if taken == 0:
		save.killed = 0
		await game.say("Take these. You will need them.")
		game.give(HERB, 2)
	_show_count()


func _pay() -> void:
	save.paid = true
	_show_count()
	player.gold += PAY
	player.gain_experience(200)
	await game.say("It is quiet at last. This is all I have. It is yours.")


func _show_count() -> void:
	var under_way: bool = save.has("killed") and not save.get("paid", false)
	show_text("count", "Killed: %d of %d" % [save.killed, setting("wanted")] if under_way else "", Vector2(0.5, 0.05))
