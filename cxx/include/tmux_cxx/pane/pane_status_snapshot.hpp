#pragma once

#include <tmux_cxx/identity.hpp>

#include <string>

namespace tmux_cxx {
/** @brief Copy terminal storage and completed-program facts for one pane.
 * @ingroup panes */
struct PaneStatusSnapshot {
    /** @brief Server instance owning this pane identity. */
    std::string server_instance;
    /** @brief Pane whose retained terminal and completed-program state were observed. */
    PaneId pane;
    /** @brief Retained primary scrollback rows, including while the alternate screen is active. */
    std::uint32_t history_size;
    /** @brief Maximum retained primary scrollback rows. */
    std::uint32_t history_limit;
    /** @brief Bytes requested by live libvterm allocations plus retained C++ history cell capacity.
     *
     * Includes parser and primary/alternate screens. Excludes accounting headers, deque storage,
     * and allocator overhead; differs from tmux's grid-only metric. */
    std::uint64_t history_bytes;
    /** @brief Whether the PTY closed and an owned child wait status was collected. */
    bool dead;
    /** @brief Terminal revision plus one after completed-program death.
     *
     * Independent of server metadata revisions. */
    std::uint64_t revision;
};
} // namespace tmux_cxx
