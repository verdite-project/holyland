## Strange Lights: effects of the mod's own (content.json's "effects"). The Lantern Rod casts a fire ball that is blue, large and slow;
## Falling Star throws one that falls and bursts; and where an enemy dies its soul is seen to leave.
extends HolylandModBehavior

const ROD := "strange_lights/lantern_rod"
const SOUL := "strange_lights/soul"


func on_map_entered(_map: int) -> void:
	if not save.has("rod"):
		save.rod = true
		game.give(ROD)


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	game.show_effect(SOUL, enemy.position + Vector3.UP, Vector3.UP)
