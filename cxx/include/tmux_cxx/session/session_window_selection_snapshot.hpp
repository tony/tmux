#pragma once

#include <tmux_cxx/identity.hpp>

#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Copy session-owned current and previous membership selection without changing shared
 * windows.
 * @ingroup sessions */
struct SessionWindowSelectionSnapshot {
    /** @brief Server lifetime owning these memberships. */
    std::string server_instance;
    /** @brief Session whose selection history was observed. */
    SessionId session;
    /** @brief Currently selected membership in this session. */
    WindowLinkId current_link;
    /** @brief Most recently selected surviving alternative. */
    std::optional<WindowLinkId> previous_link;
    /** @brief Session metadata revision observed by this query. */
    std::uint64_t revision;
};
} // namespace tmux_cxx
