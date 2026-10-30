#include "commands/format_command_options.hpp"

#include <array>

namespace tmux_cxx::commands {
namespace {
/** @brief Map a validated flag to its presence bit and optional owned value. */
struct FormatFlagDescription {
    char spelling;          ///< Short spelling within a grouped flag argument.
    FormatCommandFlag flag; ///< Closed flag identity retained by the read request.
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

Result<FormatCommandOptions> read_format_command_options(const CommandArguments &arguments) {
    FormatCommandOptions options;
    for (const auto &description : flags) {
        if (!arguments.flag(description.spelling))
            continue;
        options.flags |= format_flag_mask(description.flag);
        if (const auto value = arguments.value(description.spelling); value && description.value)
            options.*(description.value) = std::string(*value);
    }
    if (!arguments.positional().empty())
        options.message = arguments.positional().front();
    if (options.expression && options.message) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "only one of -F or argument must be given"});
    }
    return options;
}
} // namespace tmux_cxx::commands
