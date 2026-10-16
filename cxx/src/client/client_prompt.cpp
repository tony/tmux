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

#include "client/client_prompt.hpp"

#include "client/prompt_history.hpp"
#include "commands/command.hpp"
#include "text/utf8_encode.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Find the preceding scalar boundary in valid UTF-8 from a nonzero byte cursor. */
std::size_t previous_scalar_boundary(std::string_view text, std::size_t cursor) {
    do {
        --cursor;
    } while (cursor != 0 && (static_cast<unsigned char>(text[cursor]) & 0xc0U) == 0x80U);
    return cursor;
}

/** @brief Find the following scalar boundary in valid UTF-8 from a cursor before its end. */
std::size_t next_scalar_boundary(std::string_view text, std::size_t cursor) {
    do {
        ++cursor;
    } while (cursor < text.size() && (static_cast<unsigned char>(text[cursor]) & 0xc0U) == 0x80U);
    return cursor;
}
} // namespace

ClientPrompt::ClientPrompt(commands::CommandContext context) : context_(std::move(context)) {}

Result<PromptKeyResult> ClientPrompt::handle_key(key_table::KeyCode key, PromptHistory &history) {
    using namespace key_table;
    if (completed_ || key.modifiers != KeyModifier::none) {
        return PromptKeyResult::unchanged;
    }
    if (key == escape_key || key == control_key('c') || key == control_key('g')) {
        completed_ = true;
        return PromptKeyResult::cancelled;
    }
    if (key.value == '\r' || key.value == '\n') {
        if (auto recorded = history.record(text_); !recorded) {
            return std::unexpected(recorded.error());
        }
        completed_ = true;
        return PromptKeyResult::accepted;
    }
    if (key == up_key || key == control_key('p')) {
        history_position_ = std::min(history_position_, history.size());
        if (history_position_ == history.size()) {
            return PromptKeyResult::unchanged;
        }
        return recall_history(history_position_ + 1, history);
    }
    if (key == down_key || key == control_key('n')) {
        const auto position = std::min(history_position_, history.size());
        return recall_history(position == 0 ? 0 : position - 1, history);
    }

    const auto previous_cursor = cursor_;
    if (key == left_key || key == control_key('b')) {
        if (cursor_ != 0) {
            cursor_ = previous_scalar_boundary(text_, cursor_);
        }
    } else if (key == right_key || key == control_key('f')) {
        if (cursor_ != text_.size()) {
            cursor_ = next_scalar_boundary(text_, cursor_);
        }
    } else if (key == home_key || key == control_key('a')) {
        cursor_ = 0;
    } else if (key == end_key || key == control_key('e')) {
        cursor_ = text_.size();
    } else if (key.value == 0x7f || key == control_key('h')) {
        if (cursor_ != 0) {
            cursor_ = previous_scalar_boundary(text_, cursor_);
            text_.erase(cursor_, previous_cursor - cursor_);
            return PromptKeyResult::changed;
        }
    } else if (key == delete_key || key == control_key('d')) {
        if (cursor_ != text_.size()) {
            text_.erase(cursor_, next_scalar_boundary(text_, cursor_) - cursor_);
            return PromptKeyResult::changed;
        }
    } else if (key == control_key('u')) {
        if (!text_.empty()) {
            text_.clear();
            cursor_ = 0;
            return PromptKeyResult::changed;
        }
    } else if (key.value >= 0x20 && (key.value < 0x7f || key.value >= 0xa0) &&
               key.value <= 0x10ffff) {
        if (key.value >= 0xd800 && key.value <= 0xdfff) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid prompt Unicode scalar"});
        }
        std::string encoded;
        text::append_utf8(encoded, static_cast<char32_t>(key.value));
        if (encoded.size() > commands::command_group_byte_limit - text_.size()) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "prompt command exceeds its byte bound"});
        }
        text_.insert(cursor_, encoded);
        cursor_ += encoded.size();
        return PromptKeyResult::changed;
    }
    return cursor_ == previous_cursor ? PromptKeyResult::unchanged : PromptKeyResult::changed;
}

PromptKeyResult ClientPrompt::recall_history(std::size_t position, const PromptHistory &history) {
    auto recalled =
        position == 0 ? std::optional<std::string>{std::string{}} : history.recall(position - 1);
    if (!recalled) {
        return PromptKeyResult::unchanged;
    }
    const bool changed = text_ != *recalled || cursor_ != recalled->size();
    text_ = std::move(*recalled);
    cursor_ = text_.size();
    history_position_ = position;
    return changed ? PromptKeyResult::changed : PromptKeyResult::unchanged;
}

ClientPromptSnapshot ClientPrompt::snapshot() const { return {":", text_, cursor_}; }

const commands::CommandContext &ClientPrompt::context() const noexcept { return context_; }
} // namespace tmux_cxx
