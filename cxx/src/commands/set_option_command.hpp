#pragma once

#include "commands/command_description.hpp"
#include "key_table/single_byte_key_parser.hpp"
#include "session/session_options.hpp"
#include "window/window_options.hpp"
#include "window_link/window_target.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/set_session_option.hpp>
#include <tmux_cxx/window/operations/read_window.hpp>
#include <tmux_cxx/window/operations/set_window_option.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <string>
#include <variant>

namespace tmux_cxx {
/** @brief Select set-option scope through immutable definitions before invoking typed assignments.
 */
struct SetOptionCommand {
    /** @brief Retain an exact session target until execution resolves current server state. */
    struct SessionTargetText {
        std::string session; ///< Exact session name or dollar-prefixed identity.
    };
    /** @brief Distinguish global session defaults from a session target awaiting resolution. */
    using SessionTarget = std::variant<GlobalSessionOptions, SessionTargetText>;
    /** @brief Distinguish global window defaults from an indexed membership awaiting resolution. */
    using WindowTarget = std::variant<GlobalWindowOptions, SessionWindowTarget>;
    /** @brief Retain one global or targeted session-option assignment until execution. */
    struct SessionAssignment {
        SessionTarget target; ///< Global defaults or an unresolved session target.
        std::string name;     ///< Canonical implemented session option name.
        std::string value;    ///< Tmux text parsed by the session option catalog.
    };
    /** @brief Retain one global or targeted window-option assignment until execution. */
    struct WindowAssignment {
        WindowTarget target; ///< Global defaults or an unresolved indexed membership.
        std::string name;    ///< Canonical implemented window option name.
        std::string value;   ///< Tmux text parsed by the window option catalog.
    };
    /** @brief Retain an assignment's storage owner independently of its command hook target. */
    struct Request {
        std::variant<SessionAssignment, WindowAssignment> assignment; ///< Concrete option owner.
        std::optional<std::string> target; ///< Original final target, including global assignments.
    };
    static constexpr std::array<std::string_view, 1> aliases{"set"}; ///< Stock tmux alias.
    static constexpr std::array flags{
        commands::CommandFlag{'g', commands::CommandFlagArgument::none},
        commands::CommandFlag{'w', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Storage scope and command target share stock flag parsing.
    static constexpr std::array operations{
        SetSessionOption::description.id, SetWindowOption::description.id,
        ListClients::description.id,      ListSessions::description.id,
        ListWindowLinks::description.id,  ListPanes::description.id,
        ReadWindow::description.id};
    ///< Assignment and retained hook-target prerequisites.
    /** @brief Supported scopes and value grammar borrowed from option owners. */
    static constexpr std::array<std::string_view, 4> notes{
        session_options::support, window_options::support, key_table::single_byte_key_support,
        "set-option supports global or exact targeted assignments; -w forces window scope; "
        "repeated targets retain their values for hooks while the last selects execution; "
        "-g selects storage independently of -t; unset and implicit assignments are unsupported"};
    /** @brief Declare set-option spellings and every scoped operation its definitions may select.
     */
    static constexpr commands::CommandDescription description{
        .name = "set-option",
        .syntax = "set-option [-w] (-g [-t target] | -t target) [--] option value",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-set-option", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 2, 2}};
    /** @brief Require explicit global or targeted assignment and select its definition-owned scope.
     */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Parse the same flags while requiring a window-scoped option definition. */
    static Result<WindowAssignment> read_window(const commands::CommandArguments &arguments);
    /** @brief Resolve the assignment's current owner and invoke its typed operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
    /** @brief Resolve one indexed membership and assign its shared window option. */
    static Result<commands::CommandOutcome> execute_window(commands::CommandInvocation &invocation,
                                                           WindowAssignment request);
};
} // namespace tmux_cxx
