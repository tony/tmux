#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::terminal {
/** @brief Measure a Unicode scalar with the parser's cell-width table; controls may return -1.
 * @details Invalid Unicode scalars return invalid_argument; combining scalars retain zero width.
 */
Result<int> scalar_width(char32_t scalar);
} // namespace tmux_cxx::terminal
