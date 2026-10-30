#pragma once

#include <cstddef>

namespace tmux_cxx::key_table {
inline constexpr std::size_t maximum_tables = 128;     ///< Named and client-retained table objects.
inline constexpr std::size_t maximum_bindings = 1024;  ///< Live definitions across those objects.
inline constexpr std::size_t maximum_commands = 2048;  ///< Commands retained by live definitions.
inline constexpr std::size_t maximum_arguments = 8192; ///< Arguments retained by live definitions.
inline constexpr std::size_t maximum_retained_bytes =
    262144;                                                  ///< Names, notes, and command charges.
inline constexpr std::size_t maximum_table_name_bytes = 128; ///< Nonempty UTF-8 names without NUL.
inline constexpr std::size_t maximum_note_bytes = 256;       ///< Optional UTF-8 notes without NUL.
} // namespace tmux_cxx::key_table
