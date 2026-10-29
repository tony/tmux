#pragma once

#include "commands/command_description.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"
#include "window/window_name.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/window/operations/rename_window.hpp>

#include <algorithm>
#include <array>

namespace tmux_cxx {
/** @brief Resolve a stock window target before renaming the shared window it retains. */
struct RenameWindowCommand {
    /** @brief Retain the membership target and replacement format until execution. */
    struct Request {
        SessionWindowTarget target; ///< Explicit session and its exact window index.
        std::string name; ///< Format expanded against the target before rename validation.
    };
    static constexpr std::array<std::string_view, 1> aliases{"renamew"}; ///< Stock tmux alias.
    static constexpr auto operations =
        /** @brief Declare the shared-window mutation and every target-context format query. */
        [] {
            std::array<protocol::native::OperationId, commands::format_target_operations.size() + 1>
                result{};
            std::ranges::copy(commands::format_target_operations, result.begin());
            result.back() = RenameWindow::description.id;
            return result;
        }(); ///< Mutation and captured format prerequisites.
    /** @brief Naming and targeting guarantees shared with window renaming. */
    static constexpr std::array<std::string_view, 4> notes{
        window_name_support, commands::format_expression_support,
        commands::format_expression_bounds_support,
        "rename-window expands one replacement format against its exact session:index target; "
        "implicit targets and automatic naming are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Explicit target flag; repeated values preserve tmux's last-value selection.
    /** @brief Borrow stock spellings and the typed rename dependency for startup validation. */
    static constexpr commands::CommandDescription description{
        .name = "rename-window",
        .syntax = "rename-window -t session:index name",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-rename-window", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 1, 1}};
    /** @brief Require an explicit membership target and one replacement format. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Resolve the current membership and invoke RenameWindow on its shared window. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
