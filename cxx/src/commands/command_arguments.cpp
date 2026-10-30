/*
 * Flag parsing and display order follow arguments.c at tmux 3.7 revision
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 *
 * Copyright (c) 2010 Nicholas Marriott <nicholas.marriott@gmail.com>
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
#include "commands/command_arguments.hpp"

#include "commands/command_display.hpp"

#include <algorithm>

namespace tmux_cxx::commands {
Result<CommandArguments> CommandArguments::parse(CommandArgumentSyntax syntax,
                                                 std::span<const std::string> arguments) {
    if (arguments.size() > command_group_argument_limit)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "too many command arguments"});
    std::size_t bytes = 0;
    for (const auto &argument : arguments) {
        if (argument.size() >= command_group_byte_limit - bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "command arguments exceed 64 KiB"});
        bytes += argument.size() + 1;
    }
    CommandArguments parsed;
    std::size_t next = 0;
    while (next < arguments.size()) {
        const auto &group = arguments[next];
        if (group.size() < 2 || group.front() != '-')
            break;
        ++next;
        if (group == "--")
            break;
        for (std::size_t index = 1; index < group.size(); ++index) {
            const auto declaration =
                std::ranges::find(syntax.flags, group[index], &CommandFlag::name);
            if (declaration == syntax.flags.end())
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "unsupported command flag"});
            auto flag = std::ranges::find(parsed.flags_, group[index], &CommandFlagValues::name);
            if (flag == parsed.flags_.end()) {
                parsed.flags_.push_back({group[index], 0, {}});
                flag = std::prev(parsed.flags_.end());
            }
            ++flag->count;
            if (declaration->argument == CommandFlagArgument::none)
                continue;
            if (index + 1 < group.size())
                flag->values.push_back(group.substr(index + 1));
            else if (next < arguments.size())
                flag->values.push_back(arguments[next++]);
            else
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              std::string("command flag -") + group[index] + " requires a value"});
            break;
        }
    }
    const auto positional = arguments.subspan(next);
    if (positional.size() < syntax.minimum_positionals ||
        positional.size() > syntax.maximum_positionals)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unexpected command argument count"});
    parsed.positional_.assign(positional.begin(), positional.end());
    std::ranges::sort(parsed.flags_, {}, &CommandFlagValues::name);
    return parsed;
}

const CommandFlagValues *CommandArguments::flag(char name) const noexcept {
    const auto found = std::ranges::find(flags_, name, &CommandFlagValues::name);
    return found == flags_.end() ? nullptr : &*found;
}

std::optional<std::string_view> CommandArguments::value(char name) const noexcept {
    const auto *found = flag(name);
    if (!found || found->values.empty())
        return std::nullopt;
    return found->values.back();
}

std::string CommandArguments::display() const {
    std::string result;
    for (const auto &flag : flags_) {
        if (flag.values.empty()) {
            if (result.empty())
                result += '-';
            result.append(flag.count, flag.name);
        }
    }
    for (const auto &flag : flags_) {
        for (const auto &value : flag.values) {
            if (!result.empty())
                result += ' ';
            result += '-';
            result += flag.name;
            result += ' ';
            result += escape_argument(value);
        }
    }
    for (const auto &value : positional_) {
        if (!result.empty())
            result += ' ';
        result += escape_argument(value);
    }
    return result;
}

std::size_t CommandArguments::text_bytes() const noexcept {
    std::size_t bytes = 0;
    for (const auto &flag : flags_)
        for (const auto &value : flag.values)
            bytes += value.size() + 1;
    for (const auto &value : positional_)
        bytes += value.size() + 1;
    return bytes;
}
} // namespace tmux_cxx::commands
