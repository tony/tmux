#pragma once

#include "client/client_key_input.hpp"
#include "client/client_status_snapshot.hpp"
#include "client/client_terminal.hpp"
#include "client/client_view.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>

#include <memory>
#include <optional>
#include <string>

namespace tmux_cxx {
namespace commands {
class CommandQueue;
}
/** @brief Retain why an attached client lost its session until its protocol completes departure. */
enum class ClientDeparture {
    detached,      ///< Explicit detachment preserves tmux's DETACH response.
    session_exited ///< Destruction of the attached session requests normal successful EXIT.
};
/** @brief Own one tmux client's attachment and terminal route independently of retained sessions.
 */
struct Client {
    /** @brief Create one unidentified connection-lifetime client at its admission revision. */
    Client(ClientId identity, std::uint64_t admitted_revision);
    /** @brief Release connection-owned terminal and queued work while preserving sessions. */
    ~Client();
    ClientId id;                      ///< Stable identity for this connection lifetime.
    std::optional<SessionId> session; ///< Currently attached retained session.
    std::optional<SessionId>
        previous_session;      ///< Prior session retained only across direct retargeting.
    std::string detached_from; ///< Session name retained during the latest departure.
    std::optional<ClientDeparture> departure; ///< Internal cause after attachment is cleared.
    std::optional<protocol::tmux::StockConnectionCompatibility>
        stock_compatibility; ///< Selected stock profile, mode support, evidence, and limitations.
    std::unique_ptr<ClientTerminal>
        terminal;             ///< Ordinary terminal route, absent for command-mode clients.
    ClientKeyInput key_input; ///< Active table and bounded bytes awaiting input routing.
    ClientView view; ///< Composed current-state view independent of the terminal delivery route.
    bool stock_identification_complete =
        false;              ///< Stock identification completed before command execution.
    std::uint64_t revision; ///< Most recent client mutation in the server revision sequence.

    /** @brief Open one empty prompt and dismiss the message; an existing prompt rejects
     * replacement.
     */
    Result<void> begin_prompt(commands::CommandContext context);
    /** @brief Edit this client's prompt, retaining completion values until its owner clears it. */
    Result<PromptKeyResult> handle_prompt_key(key_table::KeyCode key, PromptHistory &history);
    /** @brief Release the prompt while preserving shared history and any overlaid message. */
    bool clear_prompt();
    /** @brief Replace literal feedback within 4 KiB; invalid UTF-8 or excess bytes preserve state.
     */
    Result<bool> show_message(std::string_view message);
    /** @brief Dismiss feedback and reveal the retained prompt or current pane view. */
    bool clear_message();
    /** @brief Borrow the editor until clear_prompt or client destruction invalidates it. */
    const std::optional<ClientPrompt> &prompt() const noexcept;
    /** @brief Copy the visible status owner and its client-lifetime presentation revision. */
    ClientStatusSnapshot status_snapshot() const;

  private:
    friend class ClientCommandQueue;
    std::unique_ptr<commands::CommandQueue>
        command_queue_; ///< Owned groups and continuations with destruction defined out of line.
    std::optional<ClientPrompt> prompt_;   ///< Client-owned command edit, independent of its pane.
    std::optional<ClientMessage> message_; ///< Literal feedback taking precedence over the prompt.
    std::uint64_t status_revision_ = 0;    ///< Presentation freshness across open/close lifetimes.
};
} // namespace tmux_cxx
