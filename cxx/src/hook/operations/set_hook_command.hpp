#pragma once

#include "commands/command_description.hpp"
#include "commands/format_target.hpp"
#include "hook/hook_command_arguments.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/hook/operations/append_hook.hpp>
#include <tmux_cxx/hook/operations/read_hooks.hpp>
#include <tmux_cxx/hook/operations/remove_hook_member.hpp>
#include <tmux_cxx/hook/operations/set_hook.hpp>
#include <tmux_cxx/hook/operations/set_hook_member.hpp>
#include <tmux_cxx/hook/operations/unset_hook.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Adapt stock hook assignment and explicit firing to shared storage and command execution.
 */
struct SetHookCommand {
    /** @brief Select one assignment effect or explicit insertion, honoring stock flag precedence.
     */
    enum class Action { replace, append, unset, fire };
    /** @brief Retain unresolved target text and the chosen assignment or firing action. */
    struct Request {
        HookCommandTarget target; ///< Owner selection resolved against current server state.
        HookCommandName hook;     ///< Assignment name/index, or an unparsed firing-name expression.
        Action action;            ///< Firing precedes unset, which precedes append.
        std::string command_text; ///< Complete body; ignored when unsetting or firing.
    };
    static constexpr std::array flags{
        commands::CommandFlag{'g', commands::CommandFlagArgument::none},
        commands::CommandFlag{'w', commands::CommandFlagArgument::none},
        commands::CommandFlag{'p', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required},
        commands::CommandFlag{'a', commands::CommandFlagArgument::none},
        commands::CommandFlag{'u', commands::CommandFlagArgument::none},
        commands::CommandFlag{'R', commands::CommandFlagArgument::none}};
    ///< Assignment, firing, and target flags retained for automatic hook facts.
    static constexpr std::array operations{SetHook::description.id,
                                           AppendHook::description.id,
                                           SetHookMember::description.id,
                                           RemoveHookMember::description.id,
                                           UnsetHook::description.id,
                                           ReadHooks::description.id,
                                           ListClients::description.id,
                                           ListSessions::description.id,
                                           ListWindowLinks::description.id,
                                           ListPanes::description.id,
                                           ReadSessionWindowSelection::description.id,
                                           ReadWindow::description.id,
                                           ReadWindowLayout::description.id,
                                           ReadWindowZoom::description.id,
                                           ReadPaneStatus::description.id};
    ///< Assignment, inspection, and target prerequisites validated before command publication.
    static constexpr std::array<std::string_view, 7> notes{
        "set-hook assigns registered entity events and command after-hooks; unregistered "
        "assignments are rejected; -R inserts existing members without changing assignments",
        "hook bodies use registered command groups and may suspend on source-file acquisition; "
        "clientless wait-for waits and locks are rejected; asynchronous jobs remain unsupported",
        "hook targets support exact session names/$ids, session:window[.pane] indices, @window, "
        "%pane, and the queued current target; declaration scope controls irrelevant -w/-p flags",
        "hook indices are 0..2147483647; each owner retains at most 128 names, 256 members, "
        "1024 commands, and 256 KiB of names and command storage",
        "hook_assignments_validate_before_effects preserves existing assignments when a body is "
        "invalid; literal empty unindexed text creates an empty override",
        "explicit firing expands the full hook name, treats brackets literally, and ignores "
        "assignment flags and body text; unknown names insert no work",
        "explicit firing supplies only the hook name; name expansion preserves resolved target "
        "ancestors and attached-client defaults before body lookup uses a recent-session fallback"};
    ///< Stock grammar, storage limits, and validation-before-effects policy.
    static constexpr commands::CommandDescription description{
        .name = "set-hook",
        .syntax = "set-hook [-agpRuw] [-t target] hook[index] [command]",
        .aliases = {},
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-set-hook", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 1, 2}};
    ///< Supported stock entry point and native operation dependencies.
    /** @brief Parse assignment or firing flags while deferring live targets and body execution. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Apply an owner-qualified assignment or insert an explicitly requested hook. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
