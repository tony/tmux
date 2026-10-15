#pragma once

#include "client/client_message.hpp"
#include "client/client_prompt.hpp"

#include <cstdint>
#include <variant>

namespace tmux_cxx {
/** @brief Copy one client's transient status owner without borrowing its editor or message. */
struct ClientStatusSnapshot {
    std::uint64_t revision = 0; ///< Client-lifetime freshness, independent of pane and model state.
    std::variant<std::monostate, ClientPromptSnapshot, ClientMessage>
        content; ///< Messages overlay prompts; monostate restores the pane view.

    /** @brief Report whether transient client content currently owns the last physical row. */
    bool active() const noexcept { return !std::holds_alternative<std::monostate>(content); }
};
} // namespace tmux_cxx
