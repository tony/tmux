#pragma once

#include "commands/command_description.hpp"
#include "window/window_name.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/window/operations/rename_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve a stock window target before renaming the shared window it retains. */
struct RenameWindowCommand {
    /** @brief Retain the textual membership target and literal replacement name until execution. */
    struct Request {
        SessionWindowTarget target; ///< Explicit session and its exact window index.
        std::string name;           ///< Literal window name validated by RenameWindow.
    };
    static constexpr std::array<std::string_view, 1> aliases{"renamew"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        RenameWindow::description.id}; ///< Required shared-window operation.
    /** @brief Naming and targeting guarantees shared with window renaming. */
    static constexpr std::array<std::string_view, 2> notes{
        window_name_support,
        "rename-window accepts one literal name and an exact session:index target; formats, "
        "implicit targets, and automatic naming are unsupported"};
    /** @brief Borrow stock spellings and the typed rename dependency for startup validation. */
    static constexpr commands::CommandDescription description{
        .name = "rename-window",
        .syntax = "rename-window -t session:index name",
        .aliases = aliases,
        .operations = operations,
        .notes = notes};
    /** @brief Require an explicit membership target and one literal replacement name. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Resolve the current membership and invoke RenameWindow on its shared window. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
