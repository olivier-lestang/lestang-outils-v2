# Lot 653: the glue of the scene. The controller asks the service
# of the socle through the ClassDB ( the extension registers the
# class, the scene never hard-codes the answer ), the label
# carries the answer of the house.
extends Control

const EXPECTED := "the house answers with the pinned Godot 4.7.2"

func _ready() -> void:
	var socle = ClassDB.instantiate("LestangSocle")
	if socle == null:
		push_error("the socle extension never answered its class")
		get_tree().quit(1)
		return
	var answer = socle.answer()
	if answer != EXPECTED:
		push_error("the socle answered: " + str(answer))
		get_tree().quit(1)
		return
	$Answer.text = answer
