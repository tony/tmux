#pragma once

#include "client/client_status_snapshot.hpp"

#include <cstdint>
#include <optional>

namespace tmux_cxx {
/** @brief Hold clipped literal UTF-8 and an optional cursor in terminal cells. */
struct ClientStatusLine {
    std::string text;                    ///< Printable glyphs with controls represented visibly.
    std::optional<std::uint16_t> cursor; ///< Zero-based column; absent for a message.
};

/** @brief Clip whole glyphs, expose control bytes, and scroll prompt text to retain its cursor.
 * @details Reject malformed UTF-8, nonboundary cursors, and zero columns without emitting terminal
 * bytes.
 */
Result<ClientStatusLine> compose_client_status_line(const ClientStatusSnapshot &status,
                                                    std::uint16_t columns);
} // namespace tmux_cxx
