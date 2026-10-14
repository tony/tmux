/*
 * Named-layout cycling follows layout-set.c at
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac (tmux 3.7).
 *
 * Copyright (c) 2009 Nicholas Marriott <nicholas.marriott@gmail.com>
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
#include <tmux_cxx/window/operations/previous_layout.hpp>

#include "protocol/native/framing.hpp"
#include "server/state.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx {
Result<WindowSnapshot> Server::previous_layout(WindowId window_id) {
    const auto entry = state_->windows.find(window_id);
    if (entry == state_->windows.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    }
    auto preset = window_layout_presets.back().preset;
    if (entry->second.last_layout_preset) {
        auto selected = std::ranges::find(window_layout_presets, *entry->second.last_layout_preset,
                                          &WindowLayoutPresetDescription::preset);
        if (selected == window_layout_presets.end()) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "window retained an unknown layout preset"});
        }
        if (selected == window_layout_presets.begin()) {
            selected = window_layout_presets.end();
        }
        --selected;
        preset = selected->preset;
    }
    return select_layout(window_id, preset);
}

PreviousLayout::Request PreviousLayout::read(protocol::native::NativePayloadReader &reader) {
    return {WindowId{reader.u64()}};
}
Result<PreviousLayout::Response> PreviousLayout::execute(Server &server, Request request) {
    return server.previous_layout(request.window);
}
protocol::native::OperationReply PreviousLayout::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.window(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
