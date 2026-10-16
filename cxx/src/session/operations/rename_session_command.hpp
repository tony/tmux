#pragma once

#include "commands/command_registry.hpp"
#include "session/session.hpp"
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/rename_session.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve stock rename-session targets before invoking the shared typed operation. */
struct RenameSessionCommand {
    /** @brief Target text resolved at execution time and a replacement session name. */
    struct Request {
        std::string target; ///< Exact session name or dollar-prefixed identity.
        std::string name;   ///< Replacement name validated before mutation.
    };
    /** @brief Declared alternate stock spellings for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"rename"};
    static constexpr std::array operations{
        RenameSession::description.id,
        ListSessions::description.id}; ///< Mutation and target facts.
    /** @brief Naming and targeting guarantees shared with session renaming. */
    static constexpr std::array<std::string_view, 2> notes{
        session_name_support, "rename-session requires an exact session name or $identity and one "
                              "replacement name; implicit targets and other flags are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Explicit target flag; repeated values preserve tmux's last-value selection.
    /** @brief Borrowed spellings and the required native operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "rename-session",
        .syntax = "rename-session -t target name",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-rename-session", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 1, 1}};
    /** @brief Require an explicit target and one replacement name. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Resolve the target against current state and reuse native rename validation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
