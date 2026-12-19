#include "core/color.h"
#include <stdexcept>

Color Color::from_char(char c) {
    if (c == 'w' || c == 'W')
        return WHITE;
    else if (c == 'b' || c == 'B')
        return BLACK;
    throw std::runtime_error("Character not supported");
}
char Color::to_char() const {
    if (v == WHITE) {
        return 'W';
    } else if (v == BLACK)
        return 'B';
    return 'N';
}