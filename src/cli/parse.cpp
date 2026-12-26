#include "cli/manage.h"

#include <algorithm>
#include <array>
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

int parse_day(std::string_view text) {
    constexpr std::array<std::string_view, 7> names{"mon", "tue", "wed", "thu",
                                                    "fri", "sat", "sun"};
    const auto found = std::find(names.begin(), names.end(), text);
    if (found == names.end()) {
        throw std::invalid_argument("\"" + std::string(text) +
                                    "\" is not a day. Use days like mon-fri,sun, or daily.");
    }
    return static_cast<int>(found - names.begin());
}

// A whole number that uses the full text, or -1.
int parse_whole(std::string_view text) {
    int value = -1;
    const char* const end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc() && result.ptr == end ? value : -1;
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

std::vector<int> parse_days(const std::string& text) {
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    if (lower == "daily") {
        lower = "mon-sun";
    }
    std::array<bool, 7> chosen{};
    std::size_t start = 0;
    while (start <= lower.size()) {
        const std::size_t end = std::min(lower.find(',', start), lower.size());
        const std::string_view part = std::string_view(lower).substr(start, end - start);
        const std::size_t dash = part.find('-');
        const int first = parse_day(part.substr(0, dash));
        const int last = dash == std::string_view::npos ? first : parse_day(part.substr(dash + 1));
        // "sat-mon" goes on into the next week.
        for (int day = first;; day = (day + 1) % 7) {
            chosen.at(static_cast<std::size_t>(day)) = true;
            if (day == last) {
                break;
            }
        }
        start = end + 1;
    }
    std::vector<int> days;
    for (int day = 0; day < 7; ++day) {
        if (chosen.at(static_cast<std::size_t>(day))) {
            days.push_back(day);
        }
    }
    return days;
}

int parse_time(const std::string& text) {
    const std::size_t colon = text.find(':');
    if (colon != std::string::npos && text.size() == colon + 3) {
        const int hours = parse_whole(std::string_view(text).substr(0, colon));
        const int minutes = parse_whole(std::string_view(text).substr(colon + 1));
        if (hours >= 0 && minutes >= 0 && minutes < 60 &&
            (hours < 24 || (hours == 24 && minutes == 0))) {
            return (hours * 60) + minutes;
        }
    }
    throw std::invalid_argument("\"" + text + "\" is not a time. Use the form 09:30.");
}

std::optional<int> parse_minutes(const std::string& text) {
    if (text == "none") {
        return std::nullopt;
    }
    constexpr int longest = 10 * 365 * 24 * 60; // ten years
    int unit = 0;
    if (text.ends_with('m')) {
        unit = 1;
    } else if (text.ends_with('h')) {
        unit = 60;
    } else if (text.ends_with('d')) {
        unit = 24 * 60;
    }
    const int number =
        unit == 0 ? -1 : parse_whole(std::string_view(text).substr(0, text.size() - 1));
    if (number < 0 || number > longest / unit) {
        throw std::invalid_argument("\"" + text +
                                    "\" is not a length of time. Use 90m, 12h, 2d or none.");
    }
    return number * unit;
}

std::optional<double> parse_ratio(const std::string& text) {
    if (text == "none") {
        return std::nullopt;
    }
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = -1;
    stream >> value;
    if (stream.fail() || !stream.eof() || !std::isfinite(value) || value < 0) {
        throw std::invalid_argument("\"" + text +
                                    "\" is not a ratio. Use a number like 1.5, or none.");
    }
    return value;
}

} // namespace torrent::cli
