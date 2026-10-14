#include "commands/format_command_options.hpp"

#include <algorithm>
#include <array>

namespace tmux_cxx::commands {
namespace {
/** @brief Declare one flag's spelling, value arity, and destination within parsed options. */
struct FormatFlagDescription {
    char spelling;          ///< Short spelling within a grouped flag argument.
    FormatCommandFlag flag; ///< Closed flag identity used by command allowance masks.
    std::optional<std::string> FormatCommandOptions::*
        value; ///< Destination, absent for valueless flags.
};
constexpr std::array flags{
    FormatFlagDescription{'a', FormatCommandFlag::all, nullptr},
    FormatFlagDescription{'s', FormatCommandFlag::session, nullptr},
    FormatFlagDescription{'t', FormatCommandFlag::target, &FormatCommandOptions::target},
    FormatFlagDescription{'F', FormatCommandFlag::expression, &FormatCommandOptions::expression},
    FormatFlagDescription{'f', FormatCommandFlag::filter, &FormatCommandOptions::filter},
    FormatFlagDescription{'p', FormatCommandFlag::print, nullptr},
    FormatFlagDescription{'l', FormatCommandFlag::literal, nullptr}};
///< Immutable flags shared by the three format-aware stock readers.
} // namespace

Result<FormatCommandOptions> read_format_command_options(std::span<const std::string> arguments,
                                                         std::uint32_t allowed_flags,
                                                         bool allow_message) {
    FormatCommandOptions options;
    std::size_t next = 0;
    while (next < arguments.size()) {
        const auto &group = arguments[next++];
        if (group == "--") {
            break;
        }
        if (group.size() < 2 || group.front() != '-') {
            --next;
            break;
        }
        for (std::size_t index = 1; index < group.size(); ++index) {
            const auto description =
                std::ranges::find(flags, group[index], &FormatFlagDescription::spelling);
            if (description == flags.end() ||
                (allowed_flags & format_flag_mask(description->flag)) == 0) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "unsupported stock format flag"});
            }
            if (options.has(description->flag)) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "duplicate stock format flag"});
            }
            options.flags |= format_flag_mask(description->flag);
            if (description->value != nullptr) {
                if (index + 1 < group.size()) {
                    options.*(description->value) = group.substr(index + 1);
                } else if (next < arguments.size()) {
                    options.*(description->value) = arguments[next++];
                } else {
                    return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                     "stock format flag requires a value"});
                }
                break;
            }
        }
    }
    if (arguments.size() - next > (allow_message ? 1U : 0U)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unexpected stock format argument"});
    }
    if (next < arguments.size()) {
        options.message = arguments[next];
    }
    if (options.expression && options.message) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "only one of -F or argument must be given"});
    }
    return options;
}
} // namespace tmux_cxx::commands
