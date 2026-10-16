#pragma once

#include "commands/command_description.hpp"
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
/** @brief Adapt stock hook assignment syntax to shared owner-qualified operations. */
struct SetHookCommand {
    /** @brief Select replacement, sparse append, or removal without combining conflicting effects.
     */
    enum class Action { replace, append, unset };
    /** @brief Retain an unresolved owner and validated assignment syntax until execution. */
    struct Request {
        HookCommandTarget target; ///< Owner selection resolved against current server state.
        HookCommandName hook;     ///< Supported declaration and optional stock array index.
        Action action; ///< Unset takes precedence over append, matching stock flag semantics.
        std::string command_text; ///< Complete body; ignored when unsetting.
    };
    static constexpr std::array operations{
        SetHook::description.id,         AppendHook::description.id,
        SetHookMember::description.id,   RemoveHookMember::description.id,
        UnsetHook::description.id,       ReadHooks::description.id,
        ListClients::description.id,     ListSessions::description.id,
        ListWindowLinks::description.id, ListPanes::description.id};
    ///< Assignment, inspection, and target prerequisites validated before command publication.
    static constexpr std::array<std::string_view, 4> notes{
        "set-hook supports registered entity events, after-rename-session, and "
        "after-select-window; "
        "explicit firing (-R), other command after-hooks, and user hook names are unsupported",
        "hook targets support exact session names/$ids, session:window[.pane] indices, @window, "
        "%pane, and the queued current target; declaration scope controls irrelevant -w/-p flags",
        "hook indices are 0..2147483647; each owner retains at most 128 names, 256 members, "
        "1024 commands, and 256 KiB of names and command storage",
        "hook_assignments_validate_before_effects preserves existing assignments when a body is "
        "invalid; literal empty unindexed text creates an empty override"};
    ///< Stock grammar, storage limits, and validation-before-effects policy.
    static constexpr commands::CommandDescription description{
        .name = "set-hook",
        .syntax = "set-hook [-agpuw] [-t target] hook[index] [command]",
        .aliases = {},
        .operations = operations,
        .notes = notes}; ///< Supported stock entry point and native operation dependencies.
    /** @brief Parse hook assignment syntax while deferring names, targets, and bodies to execution.
     */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Resolve the live owner and apply one shared hook operation without firing the hook.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
