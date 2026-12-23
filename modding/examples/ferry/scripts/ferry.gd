## A raft that carries who steps on it to the other side, and comes back when they are off it
extends HolylandObjectBehavior

const WAY := Vector3(-5.2, 0, -9.2) # in metres, from where it lies
const SECONDS := 6.0
const PAUSE := 1.0
const SIDE := 2.0

var _here := Vector3.INF # where it lies
var _is_over := false
var _is_moving := false


func on_frame(_seconds: float) -> void:
	if _here == Vector3.INF:
		_here = object.position
	if _is_moving or _is_ridden() == _is_over: # (over there it waits for them to step off, here for them to step on)
		return
	_is_moving = true
	await game.wait(PAUSE)
	_is_over = not _is_over
	await object.move_to(_here + WAY if _is_over else _here, SECONDS)
	_is_moving = false


func on_loaded() -> void:
	_is_over = false
	_is_moving = false


func _is_ridden() -> bool:
	var off := player.position - object.position
	return player.on_ground and absf(off.x) < SIDE and absf(off.z) < SIDE and off.y > 0.0
