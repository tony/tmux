/*
 * Upstream notice for adapted portions of tmux status.c.
 * See docs/attribution.md for the source revision and C++ implementation scope.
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

#include "client/prompt_history.hpp"

#include "commands/command.hpp"
#include "text/utf8.hpp"

namespace tmux_cxx {
namespace {
constexpr std::size_t prompt_history_line_limit = 100;           ///< Maximum shared accepted lines.
constexpr std::size_t prompt_history_byte_limit = 1024U * 1024U; ///< Retained UTF-8 text bound.
} // namespace

Result<bool> PromptHistory::record(std::string_view command) {
    if (command.size() > commands::command_group_byte_limit || !text::valid_utf8(command)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid prompt history command"});
    }
    if (command.empty() || (!commands_.empty() && commands_.back() == command)) {
        return false;
    }
    commands_.emplace_back(command);
    bytes_ += command.size();
    while (commands_.size() > prompt_history_line_limit || bytes_ > prompt_history_byte_limit) {
        bytes_ -= commands_.front().size();
        commands_.pop_front();
    }
    return true;
}

std::optional<std::string> PromptHistory::recall(std::size_t newest_offset) const {
    if (newest_offset >= commands_.size()) {
        return std::nullopt;
    }
    return commands_[commands_.size() - 1 - newest_offset];
}

std::size_t PromptHistory::size() const noexcept { return commands_.size(); }
} // namespace tmux_cxx
