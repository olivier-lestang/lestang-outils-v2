// Lot 653: the answer of the socle. One method walks the check of
// the CI and the label of the scene, the text pins the version of
// the house.

#include "socle_service.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

void LestangSocle::_bind_methods() {
	ClassDB::bind_method(D_METHOD("answer"), &LestangSocle::answer);
}

LestangSocle::LestangSocle() {
}

LestangSocle::~LestangSocle() {
}

String LestangSocle::answer() {
	return String("the house answers with the pinned Godot 4.7.2");
}
