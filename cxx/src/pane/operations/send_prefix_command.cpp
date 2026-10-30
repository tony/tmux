#include "pane/operations/send_prefix_command.hpp"

#include "client/attached_client_selection.hpp"
#include "key_table/server_key_tables.hpp"

#include <tmux_cxx/server/server.hpp>

#include <utility>

namespace tmux_cxx {

Result<SendPrefixCommand::Request>
SendPrefixCommand::read(const commands::CommandArguments &arguments) {
    Request request{std::nullopt, arguments.flag('2') != nullptr};
    if (const auto text = arguments.value('t')) {
        request.target = parse_pane_target(*text);
        if (!request.target)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument,
                          "supported syntax: " + std::string(description.syntax)});
    }
    return request;
}

Result<commands::CommandReply> SendPrefixCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto prefixes = invocation.server.session_prefix_keys(target->session);
    if (!prefixes)
        return std::unexpected(prefixes.error());
    const auto prefix = request.secondary ? prefixes->prefix2 : prefixes->prefix;
    if (!prefix)
        return commands::CommandReply{commands::CommandOutcome{}};
    const auto mode = ReadCopyMode::execute(invocation.server, {target->pane});
    if (!mode)
        return std::unexpected(mode.error());
    if (mode->mode) {
        const auto options = ReadWindowOptions::execute(invocation.server, {target->window});
        if (!options)
            return std::unexpected(options.error());
        key_table::KeyBindingInvocation binding{
            invocation.server,
            invocation.context.client,
            {target->session, target->window_link, target->window, target->pane},
            false,
            &invocation};
        if (!binding.client) {
            const auto fallback =
                AttachedClientSelection::resolve(invocation.server, invocation.context);
            if (fallback)
                binding.command_client = *fallback;
        }
        const auto table = options->mode_keys == WindowModeKeys::vi ? "copy-mode-vi" : "copy-mode";
        const auto effect =
            ServerKeyTables::borrow(invocation.server).invoke(table, *prefix, binding);
        if (!effect)
            return std::unexpected(effect.error());
        return commands::CommandReply{commands::CommandOutcome{}};
    }
    if (prefix->value > 0xffU)
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "prefix requires unsupported key encoding"});
    /** @brief Retry only the retained byte's admission, preserving destination identity and
     * ignoring later mode or option changes. */
    auto resume = [owner = invocation.server.server_instance(), pane = target->pane,
                   bytes = std::string(1, static_cast<char>(prefix->value))](
                      commands::CommandInvocation &current) mutable
        -> Result<std::optional<commands::CommandOutcome>> {
        if (current.server.server_instance() != owner)
            return std::unexpected(
                TmuxError{TmuxErrorCode::wrong_server, "prefix belongs to another server"});
        if (bytes.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "prefix was already consumed"});
        const auto sent = SendPaneInput::execute(current.server, {pane, bytes});
        if (sent) {
            bytes.clear();
            return commands::CommandOutcome{};
        }
        if (sent.error().code == TmuxErrorCode::backpressure)
            return std::nullopt;
        return std::unexpected(sent.error());
    };
    auto result = resume(invocation);
    if (!result)
        return std::unexpected(result.error());
    if (*result)
        return commands::CommandReply{std::move(**result)};
    return commands::CommandReply{commands::PendingCommand{std::nullopt, std::move(resume)}};
}
} // namespace tmux_cxx
