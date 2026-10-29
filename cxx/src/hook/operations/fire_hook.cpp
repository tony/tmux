/*
 * Explicit insertion follows notify_hook and cmd_set_option_exec at tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 *
 * Copyright (c) 2012 George Nachman <tmux@georgester.com>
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
#include "hook/operations/fire_hook.hpp"

#include "client/attached_client_selection.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"
#include "hook/hook_command_target.hpp"
#include "hook/hook_invocation.hpp"
#include "server/api_catalogs.hpp"

namespace tmux_cxx {
namespace {
/** @brief Retain valid target ancestors or attached-client defaults for hook-name expansion. */
Result<std::optional<commands::CommandTarget>>
hook_name_target(commands::CommandInvocation &invocation, std::optional<std::string_view> text,
                 std::optional<commands::CommandTarget> selected) {
    if (selected)
        return selected;
    if (text) {
        const auto colon = text->find(':');
        const auto dot = colon == text->npos ? text->npos : text->find('.', colon + 1);
        for (const auto end : {dot, colon}) {
            if (end == text->npos || end == 0)
                continue;
            auto ancestor = resolve_hook_target(invocation, text->substr(0, end));
            if (ancestor)
                return *ancestor;
            if (ancestor.error().code != TmuxErrorCode::not_found &&
                ancestor.error().code != TmuxErrorCode::invalid_argument)
                return std::unexpected(ancestor.error());
        }
    }
    const auto client = AttachedClientSelection::resolve(invocation.server, invocation.context);
    if (!client) {
        if (client.error().code == TmuxErrorCode::not_found)
            return std::nullopt;
        return std::unexpected(client.error());
    }
    auto context = invocation.context;
    context.client = *client;
    context.current.reset();
    commands::CommandInvocation lookup{invocation.server, context};
    auto attached = resolve_hook_target(lookup, std::nullopt);
    if (!attached)
        return std::unexpected(attached.error());
    return *attached;
}
} // namespace

Result<void> fire_hook(commands::CommandInvocation &invocation,
                       std::optional<std::string_view> target, std::string_view name) {
    if (target && target->empty())
        target.reset();
    auto selected = resolve_hook_target(invocation, target);
    if (!selected && selected.error().code != TmuxErrorCode::not_found &&
        selected.error().code != TmuxErrorCode::invalid_argument)
        return std::unexpected(selected.error());
    const auto name_target =
        hook_name_target(invocation, target, selected ? std::optional{*selected} : std::nullopt);
    if (!name_target)
        return std::unexpected(name_target.error());
    commands::TmuxFormatContext formats;
    if (*name_target) {
        auto context = invocation.context;
        context.current = **name_target;
        commands::CommandInvocation lookup{invocation.server, context};
        auto targets = commands::capture_format_targets(lookup);
        if (!targets)
            return std::unexpected(targets.error());
        auto row = commands::resolve_format_target(*targets, std::nullopt);
        if (!row)
            return std::unexpected(row.error());
        formats = std::move(row->context);
    }
    formats.hook = invocation.context.hook;
    auto format = commands::TmuxFormat::compile(name);
    if (!format)
        return std::unexpected(format.error());
    auto expanded = format->expand(formats);
    if (!expanded)
        return std::unexpected(expanded.error());
    const auto *description = ServerApiCatalogs::borrow(invocation.server).hooks.find(*expanded);
    if (!description)
        return {};
    // Name expansion can retain partial targets or client defaults; body fallback is separate.
    if (!selected) {
        commands::CommandContext fallback;
        commands::CommandInvocation lookup{invocation.server, fallback};
        selected = resolve_hook_target(lookup, std::nullopt);
        if (!selected && selected.error().code != TmuxErrorCode::not_found)
            return std::unexpected(selected.error());
    }
    const auto current = selected ? std::optional{*selected} : std::nullopt;
    auto hook = std::make_shared<const HookInvocation>(
        HookInvocation{*description, ExplicitHookSubject{}, current});
    return insert_hook_commands(invocation, std::move(hook), current, current);
}
} // namespace tmux_cxx
