#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace input_rules {
inline constexpr std::string_view units[] = {"개", "팩", "병", "kg", "L"};
inline constexpr double maxQuantity = 1'000'000'000'000.0;
inline constexpr std::int64_t quantityScale = 1000;

inline std::string trim(const std::string& text) {
    const auto start = text.find_first_not_of(" \t\r\n\f\v");
    if (start == std::string::npos) {
        return {};
    }
    return text.substr(start, text.find_last_not_of(" \t\r\n\f\v") - start + 1);
}

inline unsigned readUtf8CodePoint(std::string_view text, std::size_t& index) {
    constexpr unsigned invalid = 0xffffffff;
    const auto lead = static_cast<unsigned char>(text[index++]);
    if (lead < 0x80) {
        return lead;
    }
    if (lead < 0xc2 || lead > 0xf4) {
        return invalid;
    }
    const int bytes = lead < 0xe0 ? 2 : (lead < 0xf0 ? 3 : 4);
    unsigned code = lead & (0x7f >> bytes);
    for (int byte = 1; byte < bytes; ++byte) {
        if (index == text.size() || (static_cast<unsigned char>(text[index]) & 0xc0) != 0x80) {
            return invalid;
        }
        code = (code << 6) | (static_cast<unsigned char>(text[index++]) & 0x3f);
    }
    constexpr unsigned minimum[] = {0, 0, 0x80, 0x800, 0x10000};
    if (code < minimum[bytes] || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) {
        return invalid;
    }
    return code;
}

inline bool validUtf8(std::string_view text) {
    for (std::size_t index = 0; index < text.size();) {
        if (readUtf8CodePoint(text, index) > 0x10ffff) {
            return false;
        }
    }
    return true;
}

inline bool validText(const std::string& text) {
    if (trim(text).empty()) {
        return false;
    }
    for (const unsigned char ch : text) {
        if (ch < 32 || ch == 127) {
            return false;
        }
    }
    return validUtf8(text);
}

inline int decimalPlaces(std::string_view unit) {
    if (unit == "kg" || unit == "L") {
        return 3;
    }
    if (unit == "개" || unit == "팩" || unit == "병") {
        return 0;
    }
    return -1;
}

inline std::int64_t quantityTicks(double quantity) {
    return std::llround(quantity * quantityScale);
}

inline double fromTicks(std::int64_t ticks) {
    return static_cast<double>(ticks) / quantityScale;
}

inline bool validQuantity(double quantity, std::string_view unit, bool allowZero) {
    const int places = decimalPlaces(unit);
    if (places < 0 || !std::isfinite(quantity) || quantity < 0 ||
        quantity > maxQuantity || (!allowZero && quantity == 0)) {
        return false;
    }
    return places == 0 ? std::trunc(quantity) == quantity
                       : fromTicks(quantityTicks(quantity)) == quantity;
}
}
