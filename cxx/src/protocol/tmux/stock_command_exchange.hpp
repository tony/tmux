#pragma once

#include "protocol/tmux/stock_client_identification.hpp"
#include <tmux_cxx/connection/stock_command_result.hpp>

#include <optional>

namespace tmux_cxx::protocol::tmux {
/** @brief Retain the tmux wire state for one outbound stock command exchange. */
class StockCommandExchange {
  public:
    /** @brief Return client replies and a result when processed server traffic ends the command. */
    struct ServerTrafficOutcome {
        std::vector<StockClientFrame>
            client_replies; ///< Client replies required by received server frames.
        std::optional<StockCommandResult>
            completed_command; ///< Completed command, present exactly once.
    };

    /** @brief Select an explicit profile before any traffic reaches a stock server. */
    explicit StockCommandExchange(TmuxProtocolProfile profile) : selected_profile_(profile) {}
    /** @brief Encode the profile's identification sequence followed by one command request. */
    Result<std::vector<StockClientFrame>>
    begin_command(const StockClientIdentification &identification,
                  std::span<const std::string> arguments);
    /** @brief Consume bounded server traffic and produce required stream acknowledgements. */
    Result<ServerTrafficOutcome> receive_server_traffic(std::span<const std::uint8_t> server_bytes);

  private:
    /** @brief Encode one declared client frame and verify its sender contract. */
    StockClientFrame
    encode_client_frame(TmuxMessage message, const Bytes &payload = {},
                        StockClientDescriptor descriptor = StockClientDescriptor::none) const;
    /** @brief Apply one validated server message to command and stream state. */
    Result<void> handle_server_message(const StockFrameHeader &header,
                                       std::span<const std::uint8_t> payload,
                                       ServerTrafficOutcome &outcome);
    /** @brief Validate and acknowledge one stdout or stderr stream opened by the stock server. */
    Result<void> open_output_stream(std::span<const std::uint8_t> payload,
                                    ServerTrafficOutcome &outcome);
    /** @brief Append bounded bytes to one previously opened command-output stream. */
    Result<void> capture_output_stream_data(std::span<const std::uint8_t> payload);
    /** @brief Remove one command-output stream after its validated close message. */
    Result<void> close_output_stream(std::span<const std::uint8_t> payload);
    /** @brief Materialize the command result from one validated exit or shutdown message. */
    void complete_command(std::span<const std::uint8_t> payload, ServerTrafficOutcome &outcome);
    /** @brief Reply to one supported or rejected server output-stream request. */
    void acknowledge_write_stream(std::uint32_t stream_id, std::uint32_t error_number,
                                  ServerTrafficOutcome &outcome) const;
    /** @brief Identify the captured destination for one open stock output stream. */
    enum class StreamTarget { standard_output, standard_error };
    /** @brief Bind one stock stream number to its captured destination. */
    struct OpenStream {
        std::uint32_t id;    ///< Server-selected stream identity.
        StreamTarget target; ///< Captured byte destination.
    };

    TmuxProtocolProfile
        selected_profile_; ///< Explicit profile borrowed from stable declaration spans.
    Bytes inbound_bytes_;  ///< Incomplete server frames retained across reads.
    std::vector<OpenStream> open_streams_; ///< Output streams admitted for byte capture.
    StockCommandResult
        pending_command_result_;    ///< Output and status accumulated before completion.
    bool command_started_ = false;  ///< Identification and command were emitted exactly once.
    bool command_finished_ = false; ///< The completed result has already left this exchange.
};
} // namespace tmux_cxx::protocol::tmux
