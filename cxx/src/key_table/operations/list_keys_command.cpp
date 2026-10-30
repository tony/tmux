/* Runtime key commands follow cmd-bind-key.c, cmd-unbind-key.c, and cmd-list-keys.c
 * at tmux 3.4 9ae69c3795ab5ef6b4d760f6398cd9281151f632 and tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 *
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
#include "key_table/operations/list_keys_command.hpp"

#include "commands/command_display.hpp"
#include "terminal/scalar_width.hpp"

#include <algorithm>

namespace tmux_cxx {
namespace {
/** @brief Measure valid snapshot text using the retained terminal parser's Unicode cell widths. */
std::size_t display_width(std::string_view text) {
    std::size_t width = 0;
    for (std::size_t index = 0; index < text.size();) {
        const auto first = static_cast<unsigned char>(text[index++]);
        char32_t scalar = first;
        std::size_t remaining = 0;
        if (first >= 0xf0) {
            scalar = first & 0x07;
            remaining = 3;
        } else if (first >= 0xe0) {
            scalar = first & 0x0f;
            remaining = 2;
        } else if (first >= 0xc0) {
            scalar = first & 0x1f;
            remaining = 1;
        }
        while (remaining-- != 0 && index < text.size())
            scalar = (scalar << 6) | (static_cast<unsigned char>(text[index++]) & 0x3f);
        const auto measured = terminal::scalar_width(scalar);
        width += measured && *measured > 0 ? static_cast<std::size_t>(*measured) : 0;
    }
    return width;
}

/** @brief Append text and trailing spaces without truncating escaped or wide key spellings. */
void append_padded(std::string &output, std::string_view text, std::size_t width) {
    output += text;
    const auto measured = display_width(text);
    if (measured < width)
        output.append(width - measured, ' ');
}

/** @brief Print one copied complete command body with modern escaping and explicit separators. */
void append_commands(std::string &output, std::span<const CommandSnapshot> definitions) {
    bool first = true;
    for (const auto &command : definitions) {
        if (!first)
            output += " \\; ";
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

Result<ListKeysCommand::Request>
ListKeysCommand::read(const commands::CommandArguments &arguments) {
    const auto table = arguments.value('T');
    if (table && table->empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key table name is empty"});
    return Request{table ? std::optional{std::string(*table)} : std::nullopt};
}

Result<commands::CommandOutcome> ListKeysCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto snapshot = ReadKeyTables::execute(invocation.server, {});
    if (!snapshot)
        return std::unexpected(snapshot.error());
    if (request.table && std::ranges::find(snapshot->tables, *request.table,
                                           &KeyTableSnapshot::name) == snapshot->tables.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "key table does not exist"});
    std::size_t table_width = 0;
    std::size_t key_width = 0;
    for (const auto &table : snapshot->tables) {
        if (request.table && table.name != *request.table)
            continue;
        for (const auto &binding : table.bindings) {
            table_width = std::max(table_width, display_width(table.name));
            key_width = std::max(key_width, display_width(binding.key));
        }
    }
    std::string output;
    for (const auto &table : snapshot->tables) {
        if (request.table && table.name != *request.table)
            continue;
        for (const auto &binding : table.bindings) {
            output += "bind-key  -T ";
            append_padded(output, table.name, table_width);
            output += ' ';
            append_padded(output, commands::escape_argument(binding.key), key_width);
            output += ' ';
            append_commands(output, binding.commands);
        }
    }
    if (const auto target =
            commands::resolve_client_command_target(invocation.server, invocation.context))
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{std::move(output), commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
