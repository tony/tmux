#include "commands/set_option_command.hpp"

#include "commands/session_target.hpp"
#include "hook/hook_command_target.hpp"
#include "session/session_options.hpp"
#include "window/window_options.hpp"

#include <concepts>

namespace tmux_cxx {
namespace {
/** @brief Select assignment storage and definition scope from validated option flags. */
Result<SetOptionCommand::Request>
read_option_assignment(const commands::CommandArguments &arguments, bool force_window_scope) {
    const bool global = arguments.flag('g');
    const bool explicit_window = arguments.flag('w');
    std::optional<std::string> target;
    if (const auto value = arguments.value('t'))
        target = *value;
    if (!global && !target) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "set-option requires -g or a -t target, an option name, and a value"});
    }
    const auto &name = arguments.positional()[0];
    const auto &value = arguments.positional()[1];
    if (!force_window_scope && !explicit_window && session_options::catalog().find(name)) {
        SetOptionCommand::SessionTarget owner = GlobalSessionOptions{};
        if (!global) {
            owner = SetOptionCommand::SessionTargetText{*target};
        }
        return SetOptionCommand::Request{
            SetOptionCommand::SessionAssignment{std::move(owner), name, value}, std::move(target)};
    }
    if (window_options::catalog().find(name) == nullptr) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "unsupported option for the selected scope"});
    }
    SetOptionCommand::WindowTarget owner = GlobalWindowOptions{};
    if (!global) {
        auto membership = parse_session_window_target(*target);
        if (!membership) {
            return std::unexpected(membership.error());
        }
        if (!membership->index) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "window option target requires session:index"});
        }
        owner = std::move(*membership);
    }
    return SetOptionCommand::Request{
        SetOptionCommand::WindowAssignment{std::move(owner), name, value}, std::move(target)};
}

/** @brief Resolve a session assignment at execution and invoke the session-owned operation. */
Result<commands::CommandOutcome>
execute_session_assignment(commands::CommandInvocation &invocation,
                           SetOptionCommand::SessionAssignment request) {
    SessionOptionTarget target = GlobalSessionOptions{};
    if (const auto *session_target =
            std::get_if<SetOptionCommand::SessionTargetText>(&request.target)) {
        auto session = commands::resolve_session_target(invocation.server, session_target->session);
        if (!session) {
            return std::unexpected(session.error());
        }
        target = *session;
    }
    auto assignment = SetSessionOption::execute(
        invocation.server, {target, std::move(request.name), std::move(request.value)});
    if (!assignment) {
        return std::unexpected(assignment.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace

Result<SetOptionCommand::Request>
SetOptionCommand::read(const commands::CommandArguments &arguments) {
    return read_option_assignment(arguments, false);
}

Result<SetOptionCommand::WindowAssignment>
SetOptionCommand::read_window(const commands::CommandArguments &arguments) {
    auto request = read_option_assignment(arguments, true);
    if (!request) {
        return std::unexpected(request.error());
    }
    return std::get<WindowAssignment>(std::move(request->assignment));
}

Result<commands::CommandOutcome>
SetOptionCommand::execute_window(commands::CommandInvocation &invocation,
                                 WindowAssignment request) {
    WindowOptionTarget target = GlobalWindowOptions{};
    if (const auto *membership = std::get_if<SessionWindowTarget>(&request.target)) {
        auto link = resolve_window_link_target(invocation.server, *membership);
        if (!link) {
            return std::unexpected(link.error());
        }
        target = link->window;
    }
    auto assignment = SetWindowOption::execute(
        invocation.server, {target, std::move(request.name), std::move(request.value)});
    if (!assignment) {
        return std::unexpected(assignment.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}

Result<commands::CommandOutcome> SetOptionCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto target = resolve_command_hook_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    auto outcome = std::visit(
        /** @brief Invoke the assignment's concrete operation after scope selection. */
        [&invocation](auto assignment) -> Result<commands::CommandOutcome> {
            if constexpr (std::same_as<decltype(assignment), SessionAssignment>) {
                return execute_session_assignment(invocation, std::move(assignment));
            } else {
                return execute_window(invocation, std::move(assignment));
            }
        },
        std::move(request.assignment));
    if (outcome && *target)
        invocation.after_hook_targets = commands::AfterHookTargets{**target, **target};
    return outcome;
}
} // namespace tmux_cxx
