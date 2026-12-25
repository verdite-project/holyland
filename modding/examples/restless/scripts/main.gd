## What the player kills rises once more, a few seconds later and behind them. After that it stays dead, until the map is entered again.
extends HolylandModBehavior

const SECONDS := 5.0
const METRES := 3.0

var _risen := {} # by number, those that had their second life


func on_map_entered(_map: int) -> void:
	_risen.clear()


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	var number := enemy.number
	if _risen.has(number):
		return
	_risen[number] = true
	await game.wait(SECONDS) # (it ends without a word when the player leaves the map)
	if game.spawn(number, player.position - player.forward() * METRES):
		game.notice("Something stirs behind you")
