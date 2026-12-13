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
template <typename T> std::optional<T> parse_number(std::string_view sv) {
    T out{};
    const auto *begin = sv.data();
    const auto *end = sv.data() + sv.size();
    auto [ptr, ec] = std::from_chars(begin, end, out);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return out;
}
std::optional<int> try_process_int(std::string_view intstring) { return parse_number<int>(intstring); }

std::optional<double> try_process_double(std::string_view doublestring) { return parse_number<double>(doublestring); }

std::optional<float> try_process_float(std::string_view floatstring) { return parse_number<float>(floatstring); }

std::optional<long> try_process_long(std::string_view longstring) { return parse_number<long>(longstring); }
} // namespace Utils