/*
 * Copyright (c) 2008 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "client/operations/command_prompt_command.hpp"

#include "client/attached_client_selection.hpp"
#include "client/client_command_output.hpp"
#include "commands/command_list.hpp"

namespace tmux_cxx {
Result<CommandPromptCommand::Request>
CommandPromptCommand::read(std::span<const std::string> arguments) {
    if (!arguments.empty())
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "command-prompt flags and templates are unsupported"});
    return Request{};
}

Result<commands::CommandReply>
CommandPromptCommand::execute(commands::CommandInvocation &invocation, Request) {
    if (!invocation.command_catalog)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "command-prompt requires the command catalog"});
    const auto client =
        AttachedClientSelection::resolve_terminal(invocation.server, invocation.context);
    if (!client)
        return std::unexpected(client.error());
    auto completion = invocation.completion();
    if (!completion)
        return std::unexpected(completion.error());
    auto edit = OpenClientPrompt::execute(invocation.server,
                                          {*client, invocation.context, std::move(*completion)});
    if (!edit)
        return std::unexpected(edit.error());
    if (!*edit)
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    /** @brief Consume one editing decision without retaining server, catalog, or client borrows. */
    auto resume = [edit = std::move(**edit),
                   prompt_client = *client](commands::CommandInvocation &current) mutable
        -> Result<std::optional<commands::CommandOutcome>> {
        auto decision = edit.take();
        if (!decision)
            return std::unexpected(decision.error());
        if (!*decision)
            return std::optional<commands::CommandOutcome>{};
        if (auto *submission = std::get_if<PromptSubmission>(&**decision)) {
            if (!current.command_catalog)
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command-prompt requires the command catalog"});
            auto list = commands::CommandList::from_control_text(*current.command_catalog,
                                                                 submission->text);
            if (!list) {
                if (list.error().operation.empty())
                    list.error().operation = description.name;
                const auto reported = ClientCommandOutput::deliver(
                    current.server, prompt_client, std::unexpected(std::move(list.error())));
                if (!reported)
                    return std::unexpected(reported.error());
            } else if (auto inserted = current.insert(*list, std::move(submission->context));
                       !inserted) {
                return std::unexpected(inserted.error());
            }
        }
        return std::optional{commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
    };
    return commands::PendingCommand{std::nullopt, std::move(resume)};
}
} // namespace tmux_cxx
