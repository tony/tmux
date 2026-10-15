#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace tmux_cxx::commands {
/** @brief Option-reader contract shared by format-aware commands. */
inline constexpr std::string_view format_command_flags_support =
    "format-command flags may be grouped and values attached; repeated flags and undeclared flags "
    "are unsupported";

/** @brief Identify the shared stock read-command flags without dispatching entity operations. */
enum class FormatCommandFlag : std::uint32_t {
    all = 1,
    session = 2,
    target = 4,
    expression = 8,
    filter = 16,
    print = 32,
    literal = 64
};
/** @brief Convert one declared flag into its immutable command allowance mask. */
constexpr std::uint32_t format_flag_mask(FormatCommandFlag flag) {
    return static_cast<std::uint32_t>(flag);
}
/** @brief Retain validated read-command options until compilation and live target resolution. */
struct FormatCommandOptions {
    std::uint32_t flags = 0;               ///< Declared flags accepted once each.
    std::optional<std::string> target;     ///< Explicit entity target resolved during execution.
    std::optional<std::string> expression; ///< Output expression supplied through -F.
    std::optional<std::string> filter;     ///< Row predicate supplied through -f.
    std::optional<std::string> message;    ///< Sole positional display message.
    /** @brief Test whether one declared flag was present in the validated arguments. */
    bool has(FormatCommandFlag flag) const { return (flags & format_flag_mask(flag)) != 0; }
};
/** @brief Parse declared grouped flags and attached values, rejecting duplicates and unexpected
 * positional arguments. */
Result<FormatCommandOptions> read_format_command_options(std::span<const std::string> arguments,
                                                         std::uint32_t allowed_flags,
                                                         bool allow_message = false);
} // namespace tmux_cxx::commands
