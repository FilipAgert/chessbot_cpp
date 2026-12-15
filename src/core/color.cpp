#include "core/color.h"

Color::Color(Color::Value v) : v(v) {}
Color Color::other() { return Color(static_cast<Value>(v ^ 0b1)); }