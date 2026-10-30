#pragma once

#include "platform/posix/owned_fd.hpp"
#include "protocol/tmux/client_file_reads.hpp"
#include "protocol/tmux/control/channel.hpp"
#include "protocol/tmux/control/selected_session_output_feed.hpp"
#include "protocol/tmux/control/session_notification_feed.hpp"
#include "protocol/tmux/imsg_codec.hpp"
#include <tmux_cxx/client/client_snapshot.hpp>
#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>
#include <tmux_cxx/protocol/tmux/stock_profile_detector.hpp>

#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <variant>

namespace tmux_cxx {
class Server;
namespace commands {
class CommandCatalog;
struct CommandQueueEvent;
} // namespace commands
namespace key_table {
class DefaultKeyBindingCatalog;
}
namespace protocol::tmux {
/** @brief Retain tmux wire state for one accepted client without owning its transport. */
class AcceptedClientProtocol {
  public:
    using Clock = std::chrono::steady_clock; ///< Monotonic stock identification deadlines.
    /** @brief Direct the event loop to deliver bytes and optionally close their transport. */
    struct TransportAction {
        Bytes outbound_bytes;           ///< Complete encoded messages awaiting transport delivery.
        bool close_after_write;         ///< Close only after every returned byte is delivered.
        bool commands_advanced = false; ///< This bounded command turn produced a queue event.
    };
    /** @brief Describe borrowed descriptor routes for one active control client. */
    struct ControlModeRoute {
        int input_descriptor;  ///< Nonblocking newline-command input route.
        int output_descriptor; ///< Nonblocking guarded-record output route.
        bool accepts_commands; ///< Admitted input remains readable while the queue head waits.
        bool output_pending;   ///< Guarded records require writable readiness.
    };
    /** @brief Describe descriptor readiness without coupling protocol state to poll constants. */
    struct ControlModeReadiness {
        bool input_ready;       ///< The input descriptor may be read without waiting.
        bool input_closed;      ///< The input descriptor reached an orderly hangup.
        bool output_ready;      ///< The output descriptor may accept queued records.
        bool output_closed;     ///< The output route can no longer deliver records.
        bool descriptor_failed; ///< A descriptor reported an invalid or error state.
    };

    /** @brief Bind accepted-client wire state to its entity and frozen keys, which outlive this
     * protocol. */
    AcceptedClientProtocol(ClientId client_id, const key_table::DefaultKeyBindingCatalog &keys)
        : client_id_(client_id), key_tables_(keys), file_reads_(client_id) {}
    /** @brief Consume bounded traffic and transferred descriptors; protocol failures close
     * admission before subsequent command effects. */
    Result<TransportAction>
    receive_client_traffic(std::span<const std::uint8_t> client_bytes,
                           std::vector<posix::OwnedFd> transferred_descriptors, Server &server,
                           const commands::CommandCatalog &command_catalog,
                           control::CommandSequence &control_sequence);
    /** @brief Return the next identification or departure-handshake deadline that closes the
     * transport. */
    std::optional<Clock::time_point> next_protocol_deadline() const;
    /** @brief Return the pending command's deadline for resumption without closing its transport.
     */
    std::optional<Clock::time_point> next_command_deadline(Server &server) const;
    /** @brief Advance this client's command queue within one readiness-turn budget. */
    Result<TransportAction> advance_command_queue(Server &server,
                                                  const commands::CommandCatalog &catalog,
                                                  control::CommandSequence &sequence);
    /** @brief Report ready queued work requiring another turn without forcing pending waits to
     * spin. */
    bool command_queue_runnable(Server &server) const;
    /** @brief Return the server-owned client corresponding to this accepted protocol lifetime. */
    ClientId client_id() const;
    /** @brief Advance output and complete requested departures after a command pass makes no
     * progress. */
    Result<TransportAction> advance_server_driven_output(Server &server,
                                                         const ClientSnapshot &client_snapshot,
                                                         bool commands_quiescent);
    /** @brief Report whether this connection has copied its subscribed pane bytes through the
     * supplied tail. */
    bool pane_output_queued(const PaneOutputCursor &tail) const;
    /** @brief Borrow active control descriptors for one event-loop readiness turn. */
    std::optional<ControlModeRoute> control_mode_route() const;
    /** @brief Execute ready control input and flush guarded output without blocking. */
    Result<TransportAction> advance_control_mode(ControlModeReadiness readiness, Server &server,
                                                 const commands::CommandCatalog &command_catalog,
                                                 control::CommandSequence &control_sequence);

  private:
    /** @brief Own profile detection and descriptors until stock identification completes. */
    struct IdentifyingPhase {
        /** @brief Start the bounded stock-identification interval. */
        IdentifyingPhase() : deadline(Clock::now() + std::chrono::milliseconds(250)) {}
        std::deque<posix::OwnedFd> transferred_descriptors; ///< Unmatched received descriptors.
        posix::OwnedFd stdin_descriptor;         ///< Identified input descriptor, when supplied.
        posix::OwnedFd stdout_descriptor;        ///< Identified output descriptor, when supplied.
        StockProfileDetector profile_detector{}; ///< Framing evidence without release inference.
        std::optional<TmuxProtocolProfile>
            selected_profile;           ///< Profile selected from wire evidence.
        std::uint64_t client_flags = 0; ///< Accumulated flags from validated identification frames.
        Clock::time_point deadline;
        ///< Bound incomplete identification without blocking other connections.
    };
    /** @brief Carry profile and policy evidence after stock admission. */
    struct StockClientAdmission {
        TmuxProtocolProfile profile;                ///< Selected wire contract.
        StockConnectionCompatibility compatibility; ///< Effective tested support contract.
    };
    /** @brief Admit exactly one command after identification. */
    struct AwaitingOneShotCommandPhase {
        StockClientAdmission admission; ///< Admitted stock-client contract.
    };
    /** @brief Retain descriptors until the packed initial control command arrives. */
    struct AwaitingControlStartCommandPhase {
        StockClientAdmission admission;            ///< Admitted control-client contract.
        std::unique_ptr<control::Channel> channel; ///< Descriptor-carried control channel.
        SessionEventCursor session_event_cursor;   ///< Baseline established before initial command.
    };
    /** @brief Retain one remote stdout or stderr stream through the complete startup list. */
    struct CommandOutputStream {
        /** @brief Distinguish unused output from opening and acknowledged file delivery. */
        enum class State { unopened, awaiting_acknowledgement, writable, closed };
        State state = State::unopened; ///< Exclusive stream state, opened once per descriptor.
        std::uint32_t identity = 0;    ///< Remote file identity independent of its descriptor.
        std::string pending_bytes;     ///< Output retained until the first acknowledgement arrives.
    };
    /** @brief Execute an admitted startup list independently of its output acknowledgements. */
    struct RunningCommandListPhase {
        StockClientAdmission admission; ///< Selected wire contract for this startup list.
        int exit_status = 0;            ///< Failure status accumulated without reversing effects.
        bool attached = false;          ///< Attachment survives the remaining admitted commands.
        std::array<CommandOutputStream, 2>
            output; ///< Distinct persistent stdout and stderr streams.
    };
    /** @brief Route terminal traffic for one attached ordinary stock client. */
    struct AttachedTerminalPhase {
        StockClientAdmission admission; ///< Interactive stock-client contract.
    };
    /** @brief Read commands and deliver guarded records for one stock control client. */
    struct ControlModePhase {
        StockClientAdmission admission;            ///< Admitted control-client contract.
        std::unique_ptr<control::Channel> channel; ///< Descriptor-carried control channel.
        control::SessionNotificationFeed
            session_notifications; ///< Committed session events after admission.
        control::SelectedSessionOutputFeed
            session_output; ///< Selected-session notice and pane cursors.
        bool startup_complete =
            false; ///< Admit descriptor input only after the startup list retires.
        bool startup_causes_reported =
            false; ///< Report retained configuration causes before the initial command guards.
    };
    /** @brief Flush final guarded records before sending the socket exit message. */
    struct DrainingControlModePhase {
        StockClientAdmission admission;            ///< Admitted control-client contract.
        std::unique_ptr<control::Channel> channel; ///< Channel retained until output drains.
    };
    /** @brief Await EXITING after the server requests ordinary-client departure. */
    struct DepartingTerminalPhase {
        StockClientAdmission admission; ///< Interactive stock-client contract.
        Clock::time_point deadline;     ///< Bound the stock exit handshake.
    };
    /** @brief Close the transport after every queued protocol byte is delivered. */
    struct ClosingTransportPhase {};
    using ProtocolPhase =
        std::variant<IdentifyingPhase, AwaitingOneShotCommandPhase,
                     AwaitingControlStartCommandPhase, RunningCommandListPhase,
                     AttachedTerminalPhase, ControlModePhase, DrainingControlModePhase,
                     DepartingTerminalPhase,
                     ClosingTransportPhase>; ///< Closed accepted-client wire phases.

    /** @brief Reject late identification and invoke registered commands under the selected
     * connection policy. */
    void consume_client_message(Server &server, const commands::CommandCatalog &command_catalog,
                                const StockFrameHeader &header,
                                std::span<const std::uint8_t> payload,
                                control::CommandSequence &control_sequence);
    /** @brief Adopt the descriptor paired with one validated terminal identification message. */
    void adopt_identification_descriptor(TmuxMessage message);
    /** @brief Accumulate validated flags so later frames cannot erase an admission constraint. */
    void record_client_flags(TmuxMessage message, std::span<const std::uint8_t> payload);
    /** @brief Admit the identified client entity under its selected profile and connection mode. */
    void complete_identification(Server &server, const commands::CommandCatalog &command_catalog,
                                 std::span<const std::uint8_t> payload);
    /** @brief Prepare and admit one startup command group before beginning execution. */
    void invoke_client_command(Server &server, const commands::CommandCatalog &command_catalog,
                               std::span<const std::uint8_t> payload,
                               control::CommandSequence &control_sequence);
    /** @brief Prepare and queue one newline group or its ordered parse error. */
    void invoke_control_command(Server &server, const commands::CommandCatalog &command_catalog,
                                std::string_view command_line);
    /** @brief Deliver bounded command results and report whether any queue event occurred. */
    bool advance_commands(Server &server, const commands::CommandCatalog &catalog,
                          control::CommandSequence &sequence);
    /** @brief Emit pending file opens and cancellations without owning configuration semantics. */
    void advance_file_reads(Server &server);
    /** @brief Queue initial control-client configuration causes without changing command status. */
    void deliver_startup_configuration_causes(Server &server);
    /** @brief Deliver one queue event without retrying the command that produced it. */
    void deliver_command_event(Server &server, const commands::CommandCatalog &catalog,
                               commands::CommandQueueEvent event,
                               std::optional<control::CommandGuard> guard);
    /** @brief Append or stream output without reopening a stock standard descriptor. */
    void queue_command_output(std::string bytes, bool succeeded);
    /** @brief Encode retained output through one acknowledged remote file stream. */
    void flush_command_output(CommandOutputStream &stream);
    /** @brief Report an output acknowledgement that must precede the next startup command. */
    bool command_output_waiting() const;
    /** @brief Close writable output streams before attachment or final command-client exit. */
    void close_command_output();
    /** @brief Close acknowledged streams after startup commands and their output complete. */
    void finish_command_list();
    /** @brief Borrow interactive admission even while already-admitted commands remain queued. */
    StockClientAdmission *attached_terminal_admission();
    /** @brief Deliver retained command output after the stock client acknowledges its stream. */
    void continue_command_output(std::span<const std::uint8_t> payload);
    /** @brief Remeasure one attached ordinary client after a validated resize message. */
    /// A resize already in flight during detach has no effects.
    void resize_attached_client(Server &server, std::span<const std::uint8_t> payload);
    /** @brief Complete detach or client-initiated exit and close after the reply is delivered. */
    void complete_client_exit(Server &server, std::span<const std::uint8_t> payload);
    /** @brief Append bounded stock replies; excessive output throws length_error and closes
     * admission. */
    void queue_server_frame(Bytes frame);
    /** @brief Encode command exit status and finish after queued output is delivered. */
    void queue_command_exit(int exit_status);
    /** @brief Return the profile used to validate the current phase's client traffic. */
    const TmuxProtocolProfile &validation_profile() const;
    /** @brief Return the detected wire profile or reject behavior before profile selection. */
    const TmuxProtocolProfile &require_selected_profile() const;
    /** @brief Test whether queued output completes this accepted protocol lifetime. */
    bool closes_after_outbound() const;

    Bytes inbound_bytes_;  ///< Partial stock frames retained across transport reads.
    Bytes outbound_bytes_; ///< Encoded replies produced by the current receive turn.
    ClientId client_id_;   ///< Server-owned client whose lifetime follows this stock connection.
    std::reference_wrapper<const key_table::DefaultKeyBindingCatalog>
        key_tables_; ///< Stationary daemon catalog borrowed through connection teardown.
    ClientFileReads file_reads_; ///< Per-connection file identities and cancellation traffic.
    ProtocolPhase phase_{};      ///< Exclusive wire phase and its phase-specific ownership.
    bool detach_waiting_for_commands_ = false;
    ///< Request another bounded turn until all command queues make no progress.
};
} // namespace protocol::tmux
} // namespace tmux_cxx
