#pragma once

#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>

namespace tmux_cxx::key_table {
/** @brief Parse decoder-representable tmux names and normalize Control character identities. */
Result<KeyCode> parse_key_name(std::string_view name);

/** @brief Format canonical names, retaining unsupported identities as unparseable diagnostics. */
std::string key_name(KeyCode key);
} // namespace tmux_cxx::key_table
