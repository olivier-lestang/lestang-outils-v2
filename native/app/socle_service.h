#ifndef LESTANG_SOCLE_SERVICE_H
#define LESTANG_SOCLE_SERVICE_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>

// Lot 653: the service of the socle. The scene asks the class
// through the ClassDB, the answer pins the Godot of the house.
class LestangSocle : public godot::RefCounted {
	GDCLASS(LestangSocle, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	godot::String answer();
	LestangSocle();
	~LestangSocle();
};

#endif
