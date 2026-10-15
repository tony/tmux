#pragma once

#include "configuration/source_file_read.hpp"
#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/protocol/bytes.hpp>
#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace tmux_cxx::configuration {
class SourceFileReader;
}

namespace tmux_cxx::protocol::tmux {
/** @brief Correlate bounded client file reads without owning command or server pointers. */
class ClientFileReads {
  public:
    /** @brief Bind file traffic to one real accepted client's lifetime. */
    explicit ClientFileReads(ClientId client) noexcept : client_(client) {}
    /** @brief Prevent duplicated remote stream ownership. */
    ClientFileReads(const ClientFileReads &) = delete;
    /** @brief Prevent assigning another connection's remote streams. */
    ClientFileReads &operator=(const ClientFileReads &) = delete;
    /** @brief Transfer connection bookkeeping and disable the moved-from adapter. */
    ClientFileReads(ClientFileReads &&other) noexcept;
    /** @brief Transfer bookkeeping after the destination transport closes. */
    ClientFileReads &operator=(ClientFileReads &&other) noexcept;
    /** @brief Emit bounded new opens and single cancellations under the selected profile. */
    Result<Bytes> advance(configuration::SourceFileReader &reader,
                          const TmuxProtocolProfile &profile);
    /** @brief Append validated data without retaining cancelled or retired stream bytes. */
    Result<void> receive_data(configuration::SourceFileReader &reader,
                              std::span<const std::uint8_t> payload,
                              const TmuxProtocolProfile &profile);
    /** @brief Complete one issued stream while preserving an earlier local terminal reason. */
    Result<void> receive_done(configuration::SourceFileReader &reader,
                              std::span<const std::uint8_t> payload,
                              const TmuxProtocolProfile &profile);
    /** @brief Close this client's domain reads without sending traffic during transport teardown.
     */
    void close(configuration::SourceFileReader &reader) noexcept;

  private:
    /** @brief Retain issued transport ownership until terminal reply or connection closure. */
    struct Read {
        configuration::SourceFileReadId
            id;                   ///< Domain acquisition identity independent of the wire.
        std::uint32_t stream;     ///< Positive client stream, excluding stdout/stderr.
        bool cancel_sent = false; ///< Cancellation already emitted for this open stream.
    };
    /** @brief Reject identities never issued by this connection, including standard output streams.
     */
    bool issued(std::uint32_t stream) const noexcept;

    ClientId client_;               ///< Actual accepted client whose requests this adapter claims.
    std::vector<Read> reads_;       ///< Bounded active and closing remote reads.
    std::uint32_t next_stream_ = 3; ///< Monotonic next identity; retired identities never recur.
    bool closed_ = false;           ///< Closed and moved-from adapters cannot admit new reads.
};
} // namespace tmux_cxx::protocol::tmux
