#pragma once

#include "client/client_key_input.hpp"
#include "client/client_status.hpp"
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
    std::optional<std::string> detach_requested_from;
    ///< First stock detach request's session name, retained across ready command-tail attachment.
    std::optional<protocol::tmux::StockConnectionCompatibility>
        stock_compatibility; ///< Selected stock profile, mode support, evidence, and limitations.
    std::unique_ptr<ClientTerminal>
        terminal;             ///< Ordinary terminal route, absent for command-mode clients.
    ClientKeyInput key_input; ///< Active table and bounded bytes awaiting input routing.
    ClientView view; ///< Composed current-state view independent of the terminal delivery route.
    ClientStatus status; ///< Client-owned editing, feedback, and presentation freshness.
    bool stock_identification_complete =
        false;                  ///< Stock identification completed before command execution.
    std::uint64_t revision;     ///< Most recent client mutation in the server revision sequence.
    std::uint64_t activity = 0; ///< Latest accepted input, attachment, or resumption sequence.

  private:
    friend class ClientCommandQueue;
    std::unique_ptr<commands::CommandQueue>
        command_queue_; ///< Owned groups and continuations with destruction defined out of line.
};
} // namespace tmux_cxx
