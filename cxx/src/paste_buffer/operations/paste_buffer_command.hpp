#pragma once

#include "commands/command_description.hpp"
#include "pane/pane_target.hpp"
#include "paste_buffer/paste_buffer_store.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/paste_buffer/operations/paste_buffer_into_pane.hpp>
#include <tmux_cxx/paste_buffer/operations/paste_top_buffer.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Translate named or default stock paste into its typed pane-input operation. */
struct PasteBufferCommand {
    /** @brief Retain buffer selection and an unresolved pane until command execution. */
    struct Request {
        std::optional<std::string> name;  ///< Absent selection uses the newest automatic buffer.
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
    };
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"pasteb"};
    static constexpr std::array operations{PasteBufferIntoPane::description.id,
                                           PasteTopBuffer::description.id,
                                           ListSessions::description.id,
                                           ListClients::description.id,
                                           ListWindowLinks::description.id,
                                           ListPanes::description.id,
                                           ReadSessionWindowSelection::description.id};
    ///< Native paste operations and execution-time target observations.
    /** @brief Store selection and input conversion shared with pane paste operations. */
    static constexpr std::array<std::string_view, 7> notes{
        paste_buffer_name_support,
        paste_buffer_input_support,
        paste_buffer_default_support,
        pane_target_support,
        pane_command_target_support,
        "paste-buffer retains its selected pane and bytes through input backpressure; "
        "cancellation discards unadmitted bytes and closed or removed panes fail the wait",
        "paste-buffer accepts an optional buffer name; delete-after, custom separators, raw "
        "paste, and bracketed paste are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'b', commands::CommandFlagArgument::required},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Ordered buffer and target values retained for hook formats; the last selects execution.
    /** @brief Borrowed spellings and the required paste-buffer operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "paste-buffer",
        .syntax = "paste-buffer [-b name] [-t target-pane]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-paste-buffer", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Parse optional buffer and pane selections without resolving live state. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Capture the destination and bytes once, suspending admission through temporary pane
     * input backpressure.
     */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request);
};
} // namespace tmux_cxx
