## tools/scripts_test.py, run "summoner": an enemy of the cemetery's is killed, brought back before the player, killed there, and brought again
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
	game.log("test: none %s, in play already %s" % [game.spawn(500), game.spawn(_wanted)])
	enemy.hurt(enemy.hp)
	await game.wait(6.0)
	game.log("test: dead, called %s" % game.spawn(_wanted, player.position + player.forward() * 3.0))
	await game.wait(5.0)
	for each in game.enemies():
		if each.number == _wanted:
			each.hurt(each.hp)
	await game.wait(6.0)
	game.log("test: once more %s" % game.spawn(_wanted))


func on_enemy_appeared(enemy: HolylandEnemy) -> void:
	if enemy.number == _wanted:
		game.log("test: it came with %d of %d hp, %.1f m away" % [enemy.hp, enemy.max_hp, enemy.position.distance_to(player.position)])


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	if enemy.number == _wanted:
		game.log("test: it died")


func on_player_hurting(hit: HolylandHit) -> void:
	hit.damage = 0
