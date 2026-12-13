#include "utils/float_int_conversion.h"
#include <cmath>
namespace Utils {

constexpr float UCI_FLOAT_SCALE = 100.0f;
int float_to_uci_int(float val) { return static_cast<int>(std::llround(val * UCI_FLOAT_SCALE)); }
float uci_int_to_float(int val) { return static_cast<float>(val) / UCI_FLOAT_SCALE; }
} // namespace Utils