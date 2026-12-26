#include "cli/manage.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace torrent::cli {

namespace {

int parse_index(std::string_view text) {
    constexpr int largest = 999'999;
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc() || result.ptr != end || value < 0 || value > largest) {
        throw std::invalid_argument("\"" + std::string(text) +
                                    "\" is not a file number. Use a list like 0,2-4.");
    }
    return value;
}

} // namespace

std::vector<int> parse_indexes(const std::string& text) {
    std::vector<int> indexes;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find(',', start), text.size());
        const std::string_view part = std::string_view(text).substr(start, end - start);
        const std::size_t dash = part.find('-');
        const int first = parse_index(part.substr(0, dash));
        const int last =
            dash == std::string_view::npos ? first : parse_index(part.substr(dash + 1));
        if (last < first) {
            throw std::invalid_argument("\"" + std::string(part) + "\" runs backwards.");
        }
        for (int index = first; index <= last; ++index) {
            indexes.push_back(index);
        }
        start = end + 1;
    }
    return indexes;
}

int parse_speed(const std::string& text) {
    if (text == "none") {
        return 0;
    }
    // Not std::stod, because that follows the language settings of the system.
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = -1;
    std::string unit;
    stream >> value;
    if (stream.fail()) {
        value = -1;
    }
    stream >> unit;
    if (unit == "K" || unit == "k") {
        value *= 1024;
    } else if (unit == "M" || unit == "m") {
        value *= 1024 * 1024;
    } else if (!unit.empty()) {
        value = -1;
    }
    if (!(value >= 0 && value <= std::numeric_limits<int>::max())) {
        throw std::invalid_argument("\"" + text +
                                    "\" is not a speed. Use a number of bytes per second, or a "
                                    "number with K or M, or none.");
    }
    return static_cast<int>(std::lround(value));
}

} // namespace torrent::cli
