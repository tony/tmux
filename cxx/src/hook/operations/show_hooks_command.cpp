/* Hook scope and array behavior reference cmd-show-options.c at tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac. */
/*
 * Copyright (c) 2007 Nicholas Marriott <nicholas.marriott@gmail.com>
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
#include "hook/operations/show_hooks_command.hpp"

#include "commands/command_display.hpp"
#include "hook/hook_command_target.hpp"

#include <algorithm>
#include <format>

namespace tmux_cxx {
namespace {
/** @brief Append one occupied or requested-empty array member without executing its commands. */
void append_hook_member(std::string &output, std::string_view name, std::uint32_t index,
                        std::span<const CommandSnapshot> definitions) {
    output += std::format("{}[{}] ", name, index);
    bool first = true;
    for (const auto &command : definitions) {
        if (!first)
            output += " ; ";
        first = false;
        output += command.name;
        for (const auto &argument : command.arguments) {
            output += ' ';
            output += commands::escape_argument(argument);
        }
    }
    output += '\n';
}
} // namespace

Result<ShowHooksCommand::Request> ShowHooksCommand::read(std::span<const std::string> arguments) {
    auto flags = read_hook_command_arguments(arguments, HookCommandKind::inspection);
    if (!flags)
        return std::unexpected(flags.error());
    const auto values = arguments.subspan(flags->next);
    if (values.size() > 1)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "supported syntax: " + std::string(description.syntax)});
    Request request{std::move(flags->target), std::nullopt};
    if (!values.empty()) {
        auto hook = read_hook_command_name(values.front());
        if (!hook)
            return std::unexpected(hook.error());
        request.hook = std::move(*hook);
    }
    return request;
}

Result<commands::CommandOutcome> ShowHooksCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto owner = resolve_hook_assignment_owner(
        invocation, request.target,
        request.hook ? std::optional<std::string_view>{request.hook->name} : std::nullopt);
    if (!owner)
        return std::unexpected(owner.error());
    auto table = ReadHooks::execute(invocation.server, {*owner});
    if (!table)
        return std::unexpected(table.error());
    std::ranges::sort(table->hooks, {}, &HookSnapshot::name);
    const bool global = std::holds_alternative<GlobalSessionHooks>(*owner) ||
                        std::holds_alternative<GlobalWindowHooks>(*owner);
    std::string output;
    for (const auto &hook : table->hooks) {
        if ((request.hook && request.hook->name != hook.name) || (!hook.members && !global))
            continue;
        if (request.hook && request.hook->index) {
            const auto index = *request.hook->index;
            const HookMemberSnapshot *selected = nullptr;
            if (hook.members) {
                const auto member =
                    std::ranges::find(*hook.members, index, &HookMemberSnapshot::index);
                if (member != hook.members->end())
                    selected = &*member;
            }
            append_hook_member(output, hook.name, index,
                               selected ? std::span<const CommandSnapshot>{selected->commands}
                                        : std::span<const CommandSnapshot>{});
        } else if (!hook.members || hook.members->empty()) {
            output += hook.name + '\n';
        } else {
            for (const auto &member : *hook.members)
                append_hook_member(output, hook.name, member.index, member.commands);
        }
    }
    return commands::CommandOutcome{std::move(output), commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
