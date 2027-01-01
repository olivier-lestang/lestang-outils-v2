# Lot 653: the headless check of the socle. The CI runs the
# pinned Godot of the house against this script, the extension
# answers the ClassDB and the answer pins the version.
extends SceneTree

const EXPECTED := "the house answers with the pinned Godot 4.7.2"

func _initialize() -> void:
	var socle = ClassDB.instantiate("LestangSocle")
	if socle == null:
		push_error("the socle extension never answered its class")
		quit(1)
		return
	var answer = socle.answer()
	if answer != EXPECTED:
		push_error("the socle answered: " + str(answer))
		quit(1)
		return
	print("socle check: " + answer)
	quit(0)
