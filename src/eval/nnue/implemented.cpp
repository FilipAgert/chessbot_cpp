// Copyright 2026 Filip Agert
#include "eval/nnue/implemented.h"
#include "eval/nnue/architectures.h"
#include "nnue/weights.h"

#include <fstream>
#include <spanstream>

namespace Eval::NNUE {
const std::string_view base_nnuefile = "nets/model_512_relu_epoch7.dat";
NNUEImpl from_str(std::string_view network_id) {
    if (network_id == "0b_16_1")
        return NNUEImpl::NoBucket16_1;
    if (network_id == "0b_32_1")
        return NNUEImpl::NoBucket32_1;
    else if (network_id == "0b_512_1")
        return NNUEImpl::NoBucket512_1;
    else
        throw std::invalid_argument("Unknown network type! Not implemented.");
}
NNUEval create_nnueval(NNUEImpl type, NetworkReader &reader) {
    switch (type) {
    case NNUEImpl::NoBucket16_1:
        return NNUEval::template create<Network_0B_16_1::Net>(reader);
    case NNUEImpl::NoBucket512_1:
        return NNUEval::template create<Network_0B_512_1::Net>(reader);
    case NNUEImpl::NoBucket32_1:
        return NNUEval::template create<Network_0B_32_1::Net>(reader);

    default:
        throw std::invalid_argument("Unknown network type!");
    }
}
std::unique_ptr<NNUEval> get_embedded_nnue() {

    std::ispanstream stream(nnue_weights);
    NetworkReader reader(stream);
    try {
        NNUEImpl nettype = from_str(reader.read_value<std::string>("NETWORK_ID"));
        return std::make_unique<NNUEval>(create_nnueval(nettype, reader));
    } catch (const std::exception &e) {
        std::cerr << "NNUE embedding could not load: " << e.what() << std::endl;
        return nullptr;
    } catch (...) {
        std::cerr << "Unknown error in loading embedded NNUE" << std::endl;
    }

    return nullptr;
}
std::unique_ptr<NNUEval> load_nnue_from_file(const std::filesystem::path &path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        std::cerr << "NNUE file does not exist: " << path << std::endl;
        return nullptr;
    }
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        std::cerr << "NNUE path is not a regular file: " << path << std::endl;
        return nullptr;
    }

    try {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            std::cerr << "Failed to open NNUE file: " << path << std::endl;
            return nullptr;
        }

        const auto size = file.tellg();
        if (size <= 0) {
            std::cerr << "NNUE file is empty: " << path << std::endl;
            return nullptr;
        }

        std::string buffer(static_cast<std::size_t>(size), '\0');
        file.seekg(0, std::ios::beg);
        if (!file.read(buffer.data(), size)) {
            std::cerr << "Failed to read NNUE file: " << path << std::endl;
            return nullptr;
        }

        std::istringstream stream(std::move(buffer), std::ios::binary);
        NetworkReader reader(stream);
        NNUEImpl nettype = from_str(reader.read_value<std::string>("NETWORK_ID"));
        return std::make_unique<NNUEval>(create_nnueval(nettype, reader));
    } catch (const std::exception &e) {
        std::cerr << "Error loading NNUE from '" << path << "': " << e.what() << std::endl;
        return nullptr;
    } catch (...) {
        std::cerr << "Unknown error loading NNUE from '" << path << "'" << std::endl;
        return nullptr;
    }
}
} // namespace Eval::NNUE
