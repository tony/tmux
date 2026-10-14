#pragma once

#include "protocol/native/framing.hpp"

#include <tmux_cxx/window/window_zoom_snapshot.hpp>

#include <stdexcept>
#include <utility>

namespace tmux_cxx {
/** @brief Encode one owner-qualified window zoom snapshot for both query and mutation replies. */
inline void write_window_zoom_snapshot(protocol::native::NativePayloadWriter &writer,
                                       const WindowZoomSnapshot &snapshot) {
    writer.string(snapshot.server_instance);
    writer.u64(snapshot.window.value);
    writer.u16(snapshot.pane ? 1 : 0);
    if (snapshot.pane) {
        writer.u64(snapshot.pane->value);
    }
    writer.u64(snapshot.revision);
}

/** @brief Decode a complete zoom snapshot and reject impossible identities, presence flags, or
 * revisions. */
inline WindowZoomSnapshot read_window_zoom_snapshot(protocol::native::NativePayloadReader &reader) {
    auto owner = reader.string();
    const auto window = WindowId{reader.u64()};
    const auto present = reader.u16();
    if (present > 1) {
        throw std::invalid_argument("invalid window zoom presence flag");
    }
    const auto pane = present != 0 ? std::optional{PaneId{reader.u64()}} : std::nullopt;
    const auto revision = reader.u64();
    reader.require_end();
    if (owner.empty() || window.value == 0 || (pane && pane->value == 0) || revision == 0) {
        throw std::invalid_argument("invalid window zoom owner, identity, or revision");
    }
    return {std::move(owner), window, pane, revision};
}
} // namespace tmux_cxx
