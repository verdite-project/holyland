## tools/scripts_test.py: takes the player from place to place in modding/examples/whole_game, for whom whole_game.pad presses the
## one key that takes, speaks and turns pages, and says what comes of it
extends HolylandModBehavior

const GATEHOUSE := 70
const UNDERCROFT := 71
const GARDEN := 72
const EMBER := "whole_game/ember"


func on_map_entered(map: int) -> void:
	game.log("test: map %d, %s" % [map, game.map_title(map)])
	match map:
		GATEHOUSE:
			await game.wait(1.0)
			game.log("test: filming %s" % game.is_filming())
			while game.is_filming():
				await game.wait(0.5)
			game.log("test: sword %d, herbs %d" % [game.count_of(160), game.count_of(6)])
			game.warp(UNDERCROFT, Vector3(7.5, 0.0, 6.0), 180.0)
		UNDERCROFT:
			while game.count_of(EMBER) == 0:
				await game.wait(0.25)
			game.log("test: has the ember")
			game.warp(GARDEN, Vector3(-4.0, 0.0, -4.3), 180.0)


func on_enemy_appeared(enemy: HolylandEnemy) -> void:
	game.log("test: %s is there" % enemy.kind_name)


func on_enemy_used(talk: HolylandTalk) -> void:
	game.log("test: used %s" % talk.enemy.kind_name)
