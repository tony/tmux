#pragma once

#include "commands/set_option_command.hpp"
#include "window/window_options.hpp"

namespace tmux_cxx {
/** @brief Adapt set-window-option spellings through the shared scoped assignment parser. */
struct SetWindowOptionCommand {
    using Request = SetOptionCommand::WindowAssignment; ///< Window assignment awaiting resolution.
    static constexpr std::array<std::string_view, 1> aliases{"setw"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        SetWindowOption::description.id}; ///< Required operation.
    /** @brief Window-option scope and assignment restrictions retained for discovery. */
    static constexpr std::array<std::string_view, 2> notes{
        window_options::support,
        "set-window-option supports global defaults or exact session:index assignments; "
        "grouped flags, attached targets, and repeated flags share set-option parsing; "
        "unset, implicit targets, show-options, and other window options are unsupported"};
    /** @brief Declare window-option spellings and their shared native dependency. */
    static constexpr commands::CommandDescription description{
        .name = "set-window-option",
        .syntax = "set-window-option [-w] (-g [-t target] | -t session:index) [--] option value",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .arguments = commands::CommandArgumentSyntax{SetOptionCommand::flags, 2, 2}};
    /** @brief Require global defaults or an indexed membership and a window option. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Resolve the shared window and invoke its registered assignment operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
