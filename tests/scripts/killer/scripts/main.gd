## tools/scripts_test.py, "restless": kills an enemy of the cemetery's twice, which the example has rise once
extends HolylandModBehavior

const CEMETERY := 2

var _wanted := -1


func on_map_entered(map: int) -> void:
	if map != CEMETERY:
		game.enter(CEMETERY)
		return
	player.base_hp = 500
	player.hp = 500
	player.heading += 180.0 # (away from the door)
	await game.wait(3.0)
	var enemy: HolylandEnemy = game.enemies()[0]
	_wanted = enemy.number
	game.log("test: it came")
	enemy.hurt(enemy.hp)


func on_enemy_appeared(enemy: HolylandEnemy) -> void:
	if enemy.number != _wanted:
		return
	var way := enemy.position - player.position
	game.log("test: it came again, behind the player %s" % (way.dot(player.forward()) < 0.0))
	await game.wait(1.0)
	enemy.hurt(enemy.hp)
	await game.wait(9.0)
	game.log("test: still dead %s" % (not enemy.alive or enemy.hp == 0))


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	if enemy.number == _wanted:
		game.log("test: it died")


func on_player_hurting(hit: HolylandHit) -> void:
	hit.damage = 0
