#pragma once

#include <tmux_cxx/terminal/terminal_history_snapshot.hpp>
#include <tmux_cxx/terminal/terminal_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <memory>
#include <string_view>

namespace tmux_cxx::terminal {
struct VTermHistoryCallbacks;
/** @brief Describe retained primary history and auditable terminal allocation requests without
 * copying cells. */
struct TerminalHistoryUsage {
    std::uint32_t
        lines; ///< Retained primary scrollback rows, including during alternate-screen use.
    std::uint32_t limit; ///< Maximum retained primary scrollback rows.
    std::uint64_t
        allocated_bytes; ///< Live libvterm requests plus retained C++ history cell capacity.
    std::uint64_t discarded_lines; ///< Primary history rows discarded since parser creation.
    std::uint64_t
        clear_count; ///< History-clear requests since parser creation, including empty clears.
};
/** @brief Own retained VT parser, screen, and bounded history; callers serialize all access. */
class TerminalState {
  public:
    /** @brief Create at most 16384 cells, 512 rows/columns, and 1000 history lines; invalid
     * dimensions throw invalid_argument. */
    explicit TerminalState(CellSize size = {24, 80}, std::size_t history_limit = 1000);
    /** @brief Release parser, screens, and terminal history without controlling a program or
     * client. */
    ~TerminalState();
    /** @brief Prevent copying a live parser and its continuation state. */
    TerminalState(const TerminalState &) = delete;
    /** @brief Prevent replacing terminal state through copy assignment. */
    TerminalState &operator=(const TerminalState &) = delete;
    /** @brief Consume output in stream order; contained callback failure reports incomplete state
     * and prevents further mutation. */
    Result<void> ingest_program_output(std::string_view bytes);
    /** @brief Resize within constructor bounds; invalid dimensions preserve state and callback
     * failures report incomplete state. */
    Result<void> resize(CellSize size);
    /** @brief Copy visible cells and cursor state; retained terminal history cannot recover
     * discarded raw output. */
    TerminalSnapshot snapshot() const;
    /** @brief Read parser freshness without allocating a copied screen. */
    std::uint64_t revision() const noexcept;
    /** @brief Copy chronological history and active visible rows without changing parser state.
     *
     * Alternate captures exclude primary history and its gap evidence. */
    TerminalHistorySnapshot history_snapshot() const;
    /** @brief Read primary history, allocation requests, and cumulative loss facts without
     * mutation. */
    TerminalHistoryUsage history_usage() const noexcept;
    /** @brief Transfer ordered terminal replies, bounded to 64 KiB, for delivery to the program. */
    std::string take_program_replies();

  private:
    friend struct VTermHistoryCallbacks;
    struct ParserState;
    std::unique_ptr<ParserState>
        parser_state_; ///< Exclusive parser, retained screen, and callback-state ownership.
};
} // namespace tmux_cxx::terminal
