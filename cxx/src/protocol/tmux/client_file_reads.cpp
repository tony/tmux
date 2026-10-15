#include "protocol/tmux/client_file_reads.hpp"

#include "configuration/source_file_reader.hpp"
#include "protocol/tmux/imsg_codec.hpp"
#include "protocol/tmux/payload_codec.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace tmux_cxx::protocol::tmux {
ClientFileReads::ClientFileReads(ClientFileReads &&other) noexcept
    : client_(std::exchange(other.client_, ClientId{})), reads_(std::move(other.reads_)),
      next_stream_(std::exchange(other.next_stream_, 3)),
      closed_(std::exchange(other.closed_, true)) {}

ClientFileReads &ClientFileReads::operator=(ClientFileReads &&other) noexcept {
    if (this != &other) {
        client_ = std::exchange(other.client_, ClientId{});
        reads_ = std::move(other.reads_);
        next_stream_ = std::exchange(other.next_stream_, 3);
        closed_ = std::exchange(other.closed_, true);
    }
    return *this;
}

bool ClientFileReads::issued(std::uint32_t stream) const noexcept {
    return stream >= 3 && stream < next_stream_;
}

Result<Bytes> ClientFileReads::advance(configuration::SourceFileReader &reader,
                                       const TmuxProtocolProfile &profile) {
    if (closed_)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "client file route is closed"});
    try {
        Bytes outbound;
        for (auto &read : reads_) {
            if (read.cancel_sent || !reader.cancelled(read.id))
                continue;
            HostPayloadWriter payload(profile);
            payload.write_u32(read.stream);
            auto frame =
                encode_imsg(message_number(TmuxMessage::read_cancel), payload.bytes(), profile);
            outbound.insert(outbound.end(), frame.begin(), frame.end());
            read.cancel_sent = true;
        }
        constexpr auto maximum_stream =
            static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
        if (next_stream_ > maximum_stream)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client file stream identities exhausted"});
        const auto capacity = configuration::source_file_read_limit - reads_.size();
        const auto remaining_streams = maximum_stream - next_stream_ + 1U;
        const auto available = std::min(capacity, static_cast<std::size_t>(remaining_streams));
        if (available == 0)
            return outbound;
        reads_.reserve(configuration::source_file_read_limit);
        for (const auto &request : reader.pending_client_reads(client_, available)) {
            HostPayloadWriter payload(profile);
            payload.write_u32(next_stream_);
            payload.write_u32(request.standard_input ? 0U
                                                     : std::numeric_limits<std::uint32_t>::max());
            payload.write_c_string(request.path);
            auto frame =
                encode_imsg(message_number(TmuxMessage::read_open), payload.bytes(), profile);
            outbound.insert(outbound.end(), frame.begin(), frame.end());
            reads_.push_back({request.id, next_stream_});
            ++next_stream_;
        }
        return outbound;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

Result<void> ClientFileReads::receive_data(configuration::SourceFileReader &reader,
                                           std::span<const std::uint8_t> payload,
                                           const TmuxProtocolProfile &profile) {
    if (closed_)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "client file route is closed"});
    try {
        if (payload.size() > profile.max_frame_bytes - profile.header_bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "client file data exceeds frame capacity"});
        HostPayloadReader fields(profile, payload);
        const auto stream = fields.read_u32();
        if (!issued(stream))
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "client file stream was never issued"});
        const auto found = std::ranges::find(reads_, stream, &Read::stream);
        if (found == reads_.end() || found->cancel_sent || reader.cancelled(found->id))
            return {};
        const auto data = payload.subspan(profile.payload_abi.int_bytes);
        const std::string_view bytes(reinterpret_cast<const char *>(data.data()), data.size());
        auto appended = reader.append(found->id, bytes);
        if (!appended && !reader.cancelled(found->id))
            return std::unexpected(std::move(appended.error()));
        return {};
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

Result<void> ClientFileReads::receive_done(configuration::SourceFileReader &reader,
                                           std::span<const std::uint8_t> payload,
                                           const TmuxProtocolProfile &profile) {
    if (closed_)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "client file route is closed"});
    try {
        HostPayloadReader fields(profile, payload);
        const auto stream = fields.read_u32();
        const auto error = fields.read_u32();
        fields.require_end();
        if (!issued(stream) || !std::in_range<int>(error))
            return std::unexpected(TmuxError{TmuxErrorCode::protocol,
                                             "invalid client file completion identity or errno"});
        const auto found = std::ranges::find(reads_, stream, &Read::stream);
        if (found == reads_.end())
            return {};
        auto finished = reader.finish(found->id, static_cast<int>(error));
        if (!finished)
            return std::unexpected(std::move(finished.error()));
        reads_.erase(found);
        return {};
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

void ClientFileReads::close(configuration::SourceFileReader &reader) noexcept {
    reader.cancel_client(client_);
    reads_.clear();
    closed_ = true;
}
} // namespace tmux_cxx::protocol::tmux
