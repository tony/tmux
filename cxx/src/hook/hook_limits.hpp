#pragma once

#include <cstddef>

namespace tmux_cxx {
inline constexpr std::size_t hook_diagnostic_count_limit = 64;
///< Maximum retained hook failures independent of primary outcomes.
inline constexpr std::size_t hook_diagnostic_byte_limit = 128U * 1024U;
///< Maximum retained hook and error text, including terminators.
inline constexpr std::size_t hook_catalog_name_limit = 128;
///< Maximum supported declarations advertised by one server.
inline constexpr std::size_t hook_table_name_limit = 128;
///< Maximum local overrides, including empty arrays.
inline constexpr std::size_t hook_table_member_limit = 256;
///< Maximum indexed bodies across one owner's hooks.
inline constexpr std::size_t hook_table_command_limit = 1024;
///< Maximum stored commands across one owner's hooks.
inline constexpr std::size_t hook_table_byte_limit = 256U * 1024U;
///< Maximum names and retained command text, including terminators, per owner.
} // namespace tmux_cxx
