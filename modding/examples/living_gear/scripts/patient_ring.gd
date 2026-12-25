## What ails its wearer is over in three seconds
extends HolylandWornBehavior

const LONGEST := 3.0


func on_frame(_seconds: float) -> void:
	if not is_worn:
		return
	for ailment: HolylandPlayer.Ailment in HolylandPlayer.Ailment.values():
		if player.ailment_seconds(ailment) > LONGEST:
			player.afflict(ailment, LONGEST)
