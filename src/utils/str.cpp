#include "utils/str.h"
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Utils {

std::vector<std::string> split(std::string_view full, char del) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t pos = full.find(del, start);
        if (pos == std::string_view::npos) {
            out.emplace_back(full.substr(start));
            break;
        }
        out.emplace_back(full.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

std::string_view trim(std::string_view full) {
    size_t start = full.find_first_not_of(' ');
    if (start == std::string_view::npos)
        return {};
    size_t stop = full.find_last_not_of(' ');
    return full.substr(start, stop - start + 1);
}

std::string join(const std::vector<std::string> &strings, char del) {
    std::string str;
    for (size_t i = 0; i < strings.size(); i++) {
        if (i != 0)
            str.push_back(del);
        str.append(strings[i]);
    }
    return str;
}

std::optional<int> try_process_int(std::string_view intstring) {
    intstring = trim(intstring);
    int value = 0;
    auto [ptr, ec] = std::from_chars(intstring.data(), intstring.data() + intstring.size(), value);
    if (ec != std::errc{} || ptr != intstring.data() + intstring.size())
        return std::nullopt;
    return value;
}

std::optional<double> try_process_double(std::string_view doublestring) {
    doublestring = trim(doublestring);
    double value = 0.0;
    auto [ptr, ec] = std::from_chars(doublestring.data(), doublestring.data() + doublestring.size(), value);
    if (ec != std::errc{} || ptr != doublestring.data() + doublestring.size())
        return std::nullopt;
    return value;
}
std::optional<float> try_process_float(std::string_view floatstring) {
    floatstring = trim(floatstring);
    float value = 0.0;
    auto [ptr, ec] = std::from_chars(floatstring.data(), floatstring.data() + floatstring.size(), value);
    if (ec != std::errc{} || ptr != floatstring.data() + floatstring.size())
        return std::nullopt;
    return value;
}

std::optional<long> try_process_long(std::string longstring) {
    long depth;
    try {
        depth = std::stol(std::string(trim(longstring)));
    } catch (const std::exception &e) {
        return {};
    }
    return std::make_optional(depth);
}
} // namespace Utils