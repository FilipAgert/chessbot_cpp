#include "search/countermove_history.h"
#include <cstring>

void CounterMoveHistory::clear() { std::memset(data->data(), 0, sizeof(data)); }