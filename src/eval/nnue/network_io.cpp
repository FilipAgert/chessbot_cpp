#include "eval/nnue/network_io.h"
#include <ostream>

namespace Eval::NNUE {
NetworkWriter::NetworkWriter(std::ostream &stream) : stream(stream) {}

void NetworkWriter::header(std::string_view h) const { stream << "% " << h << "\n"; }
NetworkReader::NetworkReader(std::istream &stream) : stream(stream) {}

void NetworkReader::expect(std::string_view header) const {
    std::string line;

    if (!std::getline(stream, line)) {
        throw std::runtime_error("Unexpected end of file; expected: " + std::string(header));
    }

    // Allow CRLF files.
    if (!line.empty() && line.back() == '\r')
        line.pop_back();

    if (line != "% " + std::string(header)) {
        throw std::runtime_error("Expected header: " + std::string(header) + ", got: " + line);
    }
}
} // namespace Eval::NNUE