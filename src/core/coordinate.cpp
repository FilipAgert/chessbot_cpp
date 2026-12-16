#include "core/coordinate.h"
#include "core/bitboard.h"
#include <stdexcept>
char Rank::as_char() const {
    uint8_t digit = rank;
    if (digit < 0 || digit > 9) {
        throw std::out_of_range("digit must be between 0 and 9");
    }
    return static_cast<char>('1' + digit);
}
char File::as_char() const {
    uint8_t f = file;
    if (file < 0 || file > 7) {
        throw std::out_of_range("File must be between 0 and 7");
    }
    return static_cast<char>('A' + f);
}
File::File(std::string_view file_str) {
    if (file_str.empty())
        throw std::runtime_error("Must pass a non-empty string");
    const int cap_diff = 'A' - 'a';
    char f = file_str[0];
    if (f >= 'a' && f <= 'z')
        f += cap_diff;

    if (!(f >= 'A' && f <= 'H'))
        throw std::out_of_range("File must be between A and H");

    file = Fl(f - 'A');
}
Rank::Rank(std::string_view rank_str) {
    if (rank_str.empty())
        throw std::runtime_error("Must pass a non-empty string");
    char r = rank_str[0];
    if (!(r >= '1' && r <= '8'))
        throw std::out_of_range("File must be between 1 and 8");

    rank = R(r - '1');
}

File Square::file() const { return File(static_cast<File::Fl>(static_cast<uint8_t>(square) & 0b111)); }
Rank Square::rank() const { return Rank(static_cast<Rank::R>(static_cast<uint8_t>(square) / 8)); }

Square Square::other_perspective() const { return Square(static_cast<S>(static_cast<uint8_t>(square) ^ 0b11111000)); }
Square Square::rotation_180() const { return Square(static_cast<S>(static_cast<uint8_t>(square) ^ 0b11111111)); }

Color Square::color() const { return (static_cast<uint8_t>(file().file) + static_cast<uint8_t>(rank().rank)) % 2 == 0 ? Color::BLACK : Color::WHITE; }

std::string Square::to_string() const {
    const char sq[2] = {file().as_char(), rank().as_char()};
    return std::string(sq, 2);
}

Square::Square(std::string_view str)
    : Square((str.size() >= 2) ? File(str.substr(0, 1)) : throw std::runtime_error("Square string must have at least 2 characters"), Rank(str.substr(1, 1))) {}