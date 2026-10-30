#include "pane/operations/send_keys_command.hpp"

#include "pane/pane_target.hpp"

#include <tmux_cxx/pane/operations/read_copy_mode.hpp>

#include <charconv>
#include <optional>
#include <utility>

namespace tmux_cxx {
const commands::CommandDescription SendKeysCommand::description{
    .name = "send-keys",
    .syntax = syntax,
    .aliases = aliases,
    .operations = copy_mode_command_operations(),
    .notes = notes,
    .after_hook = HookDescription{"after-send-keys", HookScope::session},
    .arguments = commands::CommandArgumentSyntax{flags, 1, 1}};

namespace {
/** @brief Report supported send-keys syntax before any pane or mode effects. */
TmuxError send_keys_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(SendKeysCommand::description.syntax)};
}
} // namespace

Result<SendKeysCommand::Request>
SendKeysCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.flag('X'))
        return std::unexpected(send_keys_syntax_error());
    std::optional<PaneTarget> target;
    if (const auto text = arguments.value('t')) {
        target = parse_pane_target(*text);
        if (!target)
            return std::unexpected(send_keys_syntax_error());
    }
    std::uint32_t count = 1;
    if (const auto text = arguments.value('N')) {
        const auto parsed = std::from_chars(text->data(), text->data() + text->size(), count);
        if (parsed.ec != std::errc{} || parsed.ptr != text->data() + text->size() || count == 0)
            return std::unexpected(send_keys_syntax_error());
    }
    // Stock repeat prefixes affect motions; boundary and selection factories accept only the pane.
    auto prepared = read_copy_mode_action(arguments.positional().front(), count);
    if (!prepared)
        return std::unexpected(prepared.error());
    return Request{target, std::move(*prepared)};
}

Result<commands::CommandOutcome> SendKeysCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto observed = ReadCopyMode::execute(invocation.server, {target->pane});
    if (!observed) {
        return std::unexpected(observed.error());
    }
    if (!observed->mode) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "not in a mode"});
    }
    if (auto executed = request.action.execute(invocation.server, target->pane); !executed) {
        return std::unexpected(executed.error());
    }
    invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
