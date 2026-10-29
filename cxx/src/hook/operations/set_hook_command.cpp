/* Hook scope and array behavior reference cmd-set-option.c at tmux 3.7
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
#include "hook/operations/set_hook_command.hpp"

#include "hook/hook_command_target.hpp"
#include "hook/operations/fire_hook.hpp"

#include <algorithm>

namespace tmux_cxx {
namespace {
/** @brief Preserve stock empty-array and indexed-append semantics through typed hook operations. */
Result<void> assign_hook(Server &server, HookOwner owner, SetHookCommand::Request request) {
    auto &name = request.hook.name;
    const auto index = request.hook.index;
    if (request.action == SetHookCommand::Action::unset) {
        auto removed = index ? RemoveHookMember::execute(server, {owner, std::move(name), *index})
                             : UnsetHook::execute(server, {owner, std::move(name)});
        return removed ? Result<void>{} : std::unexpected(removed.error());
    }
    if (index)
        return SetHookMember::execute(
            server, {owner, std::move(name), *index, std::move(request.command_text)});
    if (request.action == SetHookCommand::Action::append) {
        if (!request.command_text.empty()) {
            const auto appended = AppendHook::execute(
                server, {owner, std::move(name), std::move(request.command_text)});
            return appended ? Result<void>{} : std::unexpected(appended.error());
        }
        const auto table = ReadHooks::execute(server, {owner});
        if (!table)
            return std::unexpected(table.error());
        const auto hook = std::ranges::find(table->hooks, name, &HookSnapshot::name);
        if (hook != table->hooks.end() && hook->members)
            return {};
    }
    return SetHook::execute(server, {owner, std::move(name),
                                     request.command_text.empty()
                                         ? std::nullopt
                                         : std::optional{std::move(request.command_text)}});
}
} // namespace

Result<SetHookCommand::Request> SetHookCommand::read(std::span<const std::string> arguments) {
    auto flags = read_hook_command_arguments(arguments, HookCommandKind::assignment);
    if (!flags)
        return std::unexpected(flags.error());
    const auto values = arguments.subspan(flags->next);
    if (values.empty() || values.size() > 2 ||
        (!flags->unset && !flags->fire && values.size() != 2))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "supported syntax: " + std::string(description.syntax)});
    auto hook = flags->fire ? Result<HookCommandName>{{values.front(), std::nullopt}}
                            : read_hook_command_name(values.front());
    if (!hook)
        return std::unexpected(hook.error());
    return Request{std::move(flags->target), std::move(*hook),
                   flags->fire     ? Action::fire
                   : flags->unset  ? Action::unset
                   : flags->append ? Action::append
                                   : Action::replace,
                   values.size() == 2 ? values[1] : std::string{}};
}

Result<commands::CommandOutcome> SetHookCommand::execute(commands::CommandInvocation &invocation,
                                                         Request request) {
    if (request.action == Action::fire) {
        auto fired = fire_hook(invocation, request.target.text, request.hook.name);
        if (!fired)
            return std::unexpected(fired.error());
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    }
    const auto owner = resolve_hook_assignment_owner(invocation, request.target, request.hook.name);
    if (!owner)
        return std::unexpected(owner.error());
    const auto assigned = assign_hook(invocation.server, *owner, std::move(request));
    if (!assigned)
        return std::unexpected(assigned.error());
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
