#include "pane/operations/send_keys_command.hpp"

#include "pane/pane_target.hpp"

#include <tmux_cxx/pane/operations/read_copy_mode.hpp>

#include <charconv>
#include <optional>
#include <utility>

namespace tmux_cxx {
const commands::CommandDescription SendKeysCommand::description{.name = "send-keys",
                                                                .syntax = syntax,
                                                                .aliases = aliases,
                                                                .operations =
                                                                    copy_mode_command_operations(),
                                                                .notes = notes};

namespace {
/** @brief Report supported send-keys syntax before any pane or mode effects. */
TmuxError send_keys_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(SendKeysCommand::description.syntax)};
}
} // namespace

Result<SendKeysCommand::Request> SendKeysCommand::read(std::span<const std::string> arguments) {
    bool mode_action = false;
    std::optional<PaneTarget> target;
    std::optional<std::uint32_t> count;
    std::optional<std::string_view> action;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (argument == "-X") {
            if (mode_action) {
                return std::unexpected(send_keys_syntax_error());
            }
            mode_action = true;
        } else if (argument == "-t") {
            if (target || ++index == arguments.size()) {
                return std::unexpected(send_keys_syntax_error());
            }
            target = parse_pane_target(arguments[index]);
            if (!target) {
                return std::unexpected(send_keys_syntax_error());
            }
        } else if (argument == "-N") {
            if (count || ++index == arguments.size()) {
                return std::unexpected(send_keys_syntax_error());
            }
            const auto &text = arguments[index];
            std::uint32_t value = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || value == 0) {
                return std::unexpected(send_keys_syntax_error());
            }
            count = value;
        } else {
            if (index + 1 != arguments.size() || argument.empty() || argument.front() == '-') {
                return std::unexpected(send_keys_syntax_error());
            }
            action = argument;
        }
    }
    if (!mode_action || !action) {
        return std::unexpected(send_keys_syntax_error());
    }
    // Stock repeat prefixes affect motions; boundary and selection factories accept only the pane.
    auto prepared = read_copy_mode_action(*action, count.value_or(1));
    if (!prepared)
        return std::unexpected(prepared.error());
    return Request{target, std::move(*prepared)};
}

Result<commands::CommandOutcome> SendKeysCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto observed = ReadCopyMode::execute(invocation.server, {target->pane.id});
    if (!observed) {
        return std::unexpected(observed.error());
    }
    if (!observed->mode) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "not in a mode"});
    }
    if (auto executed = request.action.execute(invocation.server, target->pane.id); !executed) {
        return std::unexpected(executed.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
