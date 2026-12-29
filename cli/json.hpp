#pragma once

#include <ostream>
#include <string_view>

inline void json_string(std::ostream& output, std::string_view text) {
    constexpr std::string_view hex = "0123456789abcdef";
    output << '"';
    for (char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') {
            output << '\\' << character;
        } else if (byte < 0x20) {
            output << "\\u00" << hex[byte >> 4] << hex[byte & 0xF];
        } else {
            output << character;
        }
    }
    output << '"';
}
