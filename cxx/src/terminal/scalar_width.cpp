#include "terminal/scalar_width.hpp"

#include <cstdint>

/** @brief Borrow the pinned libvterm width function without importing its internal C header. */
extern "C" int vterm_unicode_width(std::uint32_t codepoint);

namespace tmux_cxx::terminal {
Result<int> scalar_width(char32_t scalar) {
    if (scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid Unicode scalar"});
    }
    return vterm_unicode_width(static_cast<std::uint32_t>(scalar));
}
} // namespace tmux_cxx::terminal
