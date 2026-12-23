## tools/scripts_test.py: what the game asks before it does it, played by tests/scripts/asks.pad: blows struck and taken, magic, items, objects
extends HolylandModBehavior

const CEMETERY := 2
const VILLAGE := 0 # the Village Ruins; one of its people stands at VILLAGER and has words of the game's
const VILLAGER_KIND := 107
const VILLAGER := Vector3(-43.0, 0.5, 81.1)
const BEFORE := Vector3(0.0, 0.0, 1.3)

var _target: HolylandEnemy
var _hits := 0
var _said := {}


func on_map_entered(map: int) -> void:
	game.log("test: map %d, heading %d" % [map, roundi(player.heading)])
	match map:
		CEMETERY: _run()
		VILLAGE: pass
		_: game.log("test: entering %s, no map 900 %s" % [game.enter(CEMETERY), game.map_title(900) == ""])


func _run() -> void:
	player.base_hp = 500
	player.hp = 500
	player.base_mp = 90
	player.mp = 90
	game.log("test: weapon %s" % (game.give(160) and player.equip(160) and player.weapon() == "160"))
	player.teach(1)
	game.log("test: held %s %d" % [player.hold_magic(1), player.magic_in_hand()])
	await game.wait(0.5)
	game.give(6, 2)
	player.hp = 100
	game.log("test: using %s" % player.use(6))
	await game.wait(1.0)
	var signs := game.objects().filter(func(object: HolylandObject) -> bool: return object.kind == 1)
	game.log("test: %d objects, %d signs, open %s" % [game.objects().size(), signs.size(), signs[0].open])


func on_enemy_appeared(enemy: HolylandEnemy) -> void:
	game.log("test: appeared kind %s" % enemy.kind_name)
	if game.map() == CEMETERY:
		_target = enemy


func on_enemy_killed(enemy: HolylandEnemy) -> void:
	game.log("test: killed %d" % enemy.number)
	_target = null
	await game.wait(6.0) # (the last of the blows)
	game.log("test: warping %s" % game.warp(VILLAGE, VILLAGER + BEFORE))


# Stays in front of the enemy, facing it
func on_frame(_seconds: float) -> void:
	if _target == null or not _target.alive:
		return
	var to := _target.position - player.position
	if Vector2(to.x, to.z).length() > 2.0:
		game.warp(game.map(), _target.position + Vector3(1.2, 0.0, 0.0))
	else:
		player.heading = rad_to_deg(atan2(-to.x, -to.z))


func on_item_using(use: HolylandUse) -> void:
	game.log("test: about to use %s, used up %s" % [use.item, use.used_up])
	use.used_up = false


func on_item_used(item: String) -> void:
	game.log("test: used %s, have %d, hp %d" % [item, game.count_of(item), player.hp])


func on_enemy_hurting(hit: HolylandHit) -> void:
	_once("test: hurting by_weapon %s magic '%s'" % [hit.by_weapon, hit.magic])
	hit.damage = 1 if _hits < 1 else hit.target.hp
	_hits += 1


func on_enemy_hit(hit: HolylandHit) -> void:
	_once("test: hit for %d" % hit.damage)


func on_player_hurting(hit: HolylandHit) -> void:
	hit.damage = 2


func on_player_hit(hit: HolylandHit) -> void:
	_once("test: player hit for %d by an enemy %s" % [hit.damage, hit.attacker is HolylandEnemy])


func on_magic_casting(cast: HolylandCast) -> void:
	_once("test: casting %s for %d of %d" % [cast.magic, cast.cost, player.mp])
	cast.refused = not _said.has("refused")
	_said["refused"] = true
	cast.cost = 7


func on_magic_cast(magic: String) -> void:
	_once("test: cast %s, mp %d" % [magic, player.mp])


func on_object_used(use: HolylandObjectUse) -> void:
	game.log("test: object %d kind %d" % [use.object.row, use.object.kind])


# The first time the villager says a mod's words, then the game's
func on_enemy_used(talk: HolylandTalk) -> void:
	game.log("test: used a person %s who talks %s" % [talk.enemy.kind_name, talk.game_talks])
	if _said.has("talked"):
		return
	_said["talked"] = true
	talk.game_talks = false
	game.log("test: they were told %d" % await game.choose("Is it cold outside?", ["Yes", "No"]))


func _once(line: String) -> void:
	if not _said.has(line):
		_said[line] = true
		game.log(line)
