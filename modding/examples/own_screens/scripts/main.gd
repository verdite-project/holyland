## A HUD of the mod's own: two bars in frames, made of pictures (ui/), in place of the game's. A page that a key opens and
## closes. And a menu, which holds the game while it is open.
extends HolylandModBehavior

const BAR_HEIGHT := 0.05
const BARS := {"hp": Vector2(0.03, 0.03), "mp": Vector2(0.03, 0.1)}
const FILL_INSET := Vector2(0.026, 0.015) # from the frame's top left to the fill's
const FILL_HEIGHT := 0.0214

var _drawn := {} # bar -> how much of it was shown last
var _reading := false


# (a game that is begun or loaded has the game's HUD and no pictures)
func on_loaded() -> void:
	game.show_hud(false)
	_drawn.clear()
	_reading = false


func on_frame(_seconds: float) -> void:
	_draw("hp", float(player.hp) / maxi(player.max_hp, 1))
	_draw("mp", float(player.mp) / maxi(player.max_mp, 1))


func on_key_pressed(key: String) -> void:
	match key:
		"note": _turn_note()
		"rest": _rest()


func _turn_note() -> void:
	_reading = not _reading
	if _reading:
		show_picture("note", "ui/note.png", Vector2(0.5, 0.5), 0.8)
	else:
		hide_picture("note")


# The menu: ui/menu.png has its words painted, and the mark is at one of its three lines
func _rest() -> void:
	const MARK_AT := Vector2(0.292, 0.447)
	const LINE := 0.0877
	const LINES := 3
	var line := 0
	var button := "down"
	show_picture("menu", "ui/menu.png", Vector2(0.5, 0.5), 0.5)
	while button in ["up", "down", "left", "right"]:
		show_picture("mark", "ui/mark.png", MARK_AT + Vector2(0.0, line * LINE), 0.05)
		button = await game.next_button()
		line = posmod(line + int(button == "down") - int(button == "up"), LINES)
	hide_picture("mark")
	hide_picture("menu")
	if button != "accept":
		return
	match line:
		0: player.heal(player.max_hp / 4)
		1: player.mp = mini(player.mp + player.max_mp / 4, player.max_mp)


# Only when it changed: a picture stays until it is shown otherwise
func _draw(bar: String, part: float) -> void:
	if _drawn.get(bar) == part:
		return
	var frame_at: Vector2 = BARS[bar]
	if not _drawn.has(bar):
		show_picture(bar + "_frame", "ui/frame.png", _left_at(frame_at, "frame"), BAR_HEIGHT)
	show_picture(bar, "ui/%s.png" % bar, _left_at(frame_at + FILL_INSET, bar), FILL_HEIGHT, part)
	_drawn[bar] = part


# A picture's place says how the room beside it is shared: 0 all of it to the right, 1 to the left. This gives the place that has the
# picture's own top left corner at `corner`
func _left_at(corner: Vector2, picture: String) -> Vector2:
	var height := BAR_HEIGHT if picture == "frame" else FILL_HEIGHT
	var shape := 512.0 / 56.0 if picture == "frame" else 432.0 / 24.0
	return Vector2(corner.x / (1.0 - height * shape * 3.0 / 4.0), corner.y / (1.0 - height))
