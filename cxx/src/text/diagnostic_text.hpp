#pragma once

#include "text/utf8.hpp"

#include <array>
#include <string>

namespace tmux_cxx::text {
/** @brief Append valid Unicode or escaped unsafe bytes without exceeding one diagnostic's
 * remaining budget. */
inline bool append_diagnostic_text(std::string &cause, std::string_view bytes, std::size_t limit) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    while (!bytes.empty()) {
        const auto first = static_cast<unsigned char>(bytes.front());
        std::size_t sequence = 1;
        if (first >= 0xc2 && first <= 0xdf)
            sequence = 2;
        else if (first >= 0xe0 && first <= 0xef)
            sequence = 3;
        else if (first >= 0xf0 && first <= 0xf4)
            sequence = 4;
        else if (first >= 0x80)
            sequence = 0;
        const bool preserve = first >= 0x20 && first != 0x7f && sequence != 0 &&
                              sequence <= bytes.size() &&
                              text::valid_utf8(bytes.substr(0, sequence));
        const auto appended = preserve ? sequence : 4;
        if (appended > limit - cause.size())
            return false;
        if (preserve) {
            cause.append(bytes.substr(0, sequence));
            bytes.remove_prefix(sequence);
        } else {
            const std::array escaped{'\\', 'x', digits[first >> 4], digits[first & 0x0f]};
            cause.append(escaped.data(), escaped.size());
            bytes.remove_prefix(1);
        }
    }
    return true;
}
} // namespace tmux_cxx::text
