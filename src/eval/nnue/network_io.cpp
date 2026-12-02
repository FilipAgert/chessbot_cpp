#include "eval/nnue/network_io.h"
#include <ostream>

namespace Eval::NNUE {
NetworkWriter::NetworkWriter(std::ostream &stream) : stream(stream) {}

void NetworkWriter::header(std::string_view h) const { stream << h << "\n"; }
NetworkReader::NetworkReader(std::istream &stream) : stream(stream) {}

} // namespace Eval::NNUE