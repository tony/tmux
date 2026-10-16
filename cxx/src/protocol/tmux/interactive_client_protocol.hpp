#pragma once

#include "protocol/tmux/stock_client_identification.hpp"

#include <optional>
#include <variant>

namespace tmux_cxx::protocol::tmux {
/** @brief Own outbound ordinary-client protocol state independently of process and terminal IO. */
class InteractiveClientProtocol {
  public:
    /** @brief Expose the closed lifecycle without exposing private phase payloads. */
    enum class Phase { before_begin, awaiting, attached, suspended, exiting, finished };
    /** @brief Select an ordinary output destination independently of descriptor transfer. */
    enum class OutputDestination { standard_output, standard_error };
    /** @brief Own one ordered pre-attachment output fragment for process-side delivery. */
    struct OutputChunk {
        OutputDestination destination; ///< Standard stream receiving these command-output bytes.
        Bytes bytes;                   ///< Copied bytes without text decoding or terminal parsing.
    };
    /** @brief Retain the final process status and server-reported or lifecycle exit reason. */
    struct Exit {
        int status;         ///< Process exit status, independent of persistent session lifetime.
        std::string reason; ///< Optional server message or named attachment exit reason.
    };
    /** @brief Transfer ordered protocol replies, output, and explicit process lifecycle actions. */
    struct ServerTrafficOutcome {
        std::vector<StockClientFrame> client_replies; ///< Required control replies in wire order.
        std::vector<OutputChunk> output;    ///< Standard-output/error fragments in received order.
        std::optional<Exit> completed_exit; ///< Final result emitted exactly once.
        bool attachment_started = false;    ///< READY transferred presentation to the server.
        bool suspension_requested = false;  ///< Outer process must perform job-control suspension.
    };

    /** @brief Select one explicit profile before the first identification frame is prepared. */
    explicit InteractiveClientProtocol(TmuxProtocolProfile profile) : profile_(profile) {}
    /** @brief Prepare identification and one packed startup command before awaiting attachment. */
    Result<std::vector<StockClientFrame>> begin(const StockClientIdentification &identification,
                                                std::span<const std::string> arguments);
    /** @brief Validate bounded traffic and advance attachment without reading or writing a TTY. */
    Result<ServerTrafficOutcome> receive_server_traffic(std::span<const std::uint8_t> server_bytes);
    /** @brief Retain departure until attachment resolves, then await server terminal restoration.
     */
    Result<std::vector<StockClientFrame>> request_exit();
    /** @brief Notify an attached server after SIGCONT, including resumption from its suspend
     * request. */
    Result<std::vector<StockClientFrame>> resume();
    /** @brief Ask an attached server to remeasure the transferred terminal after SIGWINCH. */
    Result<std::vector<StockClientFrame>> resize();
    /** @brief Read the lifecycle boundary without retaining a phase payload or reference. */
    Phase phase() const noexcept;
    /** @brief Read the latest complete flags value supplied during identification or MSG_FLAGS. */
    std::uint64_t client_flags() const noexcept { return client_flags_; }

  private:
    /** @brief Retain no protocol traffic before begin succeeds. */
    struct BeforeBegin {};
    /** @brief Await READY or a command failure while allowing bounded output streams. */
    struct Awaiting {
        bool exit_requested = false; ///< Defer cancellation until server ownership is known.
    };
    /** @brief Retain the active attachment while the server owns terminal input and redraw. */
    struct Attached {};
    /** @brief Await outer-process continuation after a server suspend request. */
    struct Suspended {};
    /** @brief Preserve the exit result until the server acknowledges restored terminal ownership.
     */
    struct Exiting {
        Exit result; ///< Pending completion, delivered only after MSG_EXITED.
    };
    /** @brief Reject further traffic after the final result has been transferred. */
    struct Finished {};
    /** @brief Associate one accepted stdout or stderr stream with its destination. */
    struct OpenStream {
        std::uint32_t id;              ///< Server-selected stream identity.
        OutputDestination destination; ///< Captured destination without owning a local descriptor.
    };
    /** @brief Dispatch one already validated server message under its current role and phase. */
    Result<void> handle_server_message(TmuxMessage message, std::span<const std::uint8_t> payload,
                                       ServerTrafficOutcome &outcome, std::size_t &output_bytes);
    /** @brief Admit or reject a bounded pre-attachment standard stream through WRITE_READY. */
    Result<void> open_output_stream(std::span<const std::uint8_t> payload,
                                    ServerTrafficOutcome &outcome);
    /** @brief Preserve stream interleaving and enforce per-turn and pre-attachment byte budgets. */
    Result<void> receive_output(std::span<const std::uint8_t> payload,
                                ServerTrafficOutcome &outcome, std::size_t &output_bytes);
    /** @brief Retire one known output stream without closing process-owned standard descriptors. */
    Result<void> close_output_stream(std::span<const std::uint8_t> payload);
    /** @brief Publish a final exit result and prevent subsequent protocol advancement. */
    void finish(Exit result, ServerTrafficOutcome &outcome);

    TmuxProtocolProfile profile_; ///< Explicit immutable framing and payload declarations.
    std::variant<BeforeBegin, Awaiting, Attached, Suspended, Exiting, Finished> state_;
    ///< Closed lifecycle with exit ownership confined to its handshake phase.
    Bytes inbound_;                   ///< Incomplete bounded frame bytes retained across reads.
    std::vector<OpenStream> streams_; ///< At most stdout and stderr pre-attachment streams.
    std::size_t pre_attachment_output_bytes_ = 0; ///< Cumulative output before READY.
    std::uint64_t client_flags_ = 0;              ///< Latest opaque client flags value.
};
} // namespace tmux_cxx::protocol::tmux
