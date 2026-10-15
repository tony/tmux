#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/terminal/terminal_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string_view>

namespace tmux_cxx {
/** @brief Shared-window sizing policy exposed to ordinary clients. */
inline constexpr std::string_view window_size_support =
    "the latest attached or resized client controls shared window dimensions";

class Server;
/** @brief Accept positive dimensions bounded by 512 cells per axis and 16384 total cells. */
bool valid_window_size(terminal::CellSize size) noexcept;
/** @brief Name the policy selecting shared window dimensions from attached clients. */
enum class WindowSizePolicy {
    latest ///< The most recently attached or resized client selects shared dimensions.
};

/** @brief Select and apply latest-client size offers independently of shared window geometry. */
class LatestClientWindowSize {
  public:
    /** @brief Measure a supplied ordinary client, otherwise the destination session's latest active
     * terminal. */
    static Result<std::optional<terminal::CellSize>>
    client_offer(Server &server, SessionId session, std::optional<ClientId> client = std::nullopt);
    /** @brief Capture one creation size, using 24x80 when no ordinary client offers dimensions. */
    static Result<terminal::CellSize> initial_size(Server &server, SessionId session,
                                                   std::optional<ClientId> client = std::nullopt);
    /** @brief Resize the selected window layout, every pane terminal, and affected client views. */
    static Result<void> apply(Server &server, SessionId session_id, terminal::CellSize size);
    /** @brief Apply client-selected dimensions to a shared window before session selection changes.
     */
    static Result<void> apply_to_window(Server &server, WindowId window, terminal::CellSize size);
};
} // namespace tmux_cxx
