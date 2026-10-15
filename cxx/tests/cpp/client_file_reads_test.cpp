#include "configuration/source_file_reader.hpp"
#include "protocol/tmux/client_file_reads.hpp"
#include "protocol/tmux/imsg_codec.hpp"
#include "protocol/tmux/payload_codec.hpp"

#include <array>
#include <cerrno>
#include <gtest/gtest.h>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tmux_cxx {
namespace {
using configuration::SourceFileReader;
using protocol::Bytes;
using protocol::tmux::ClientFileReads;
using protocol::tmux::HostPayloadReader;
using protocol::tmux::HostPayloadWriter;
using protocol::tmux::legacy_profile;
using protocol::tmux::modern_profile;
using protocol::tmux::TmuxMessage;
using protocol::tmux::TmuxProtocolProfile;

/** @brief Retain decoded wire fields independently of the adapter's output buffer. */
struct FileFrame {
    protocol::tmux::StockFrameHeader header; ///< Actual encoded stock frame header.
    Bytes payload;                           ///< Original host-ABI file payload.
};

/** @brief Decode complete emitted frames and reject truncated or invalid test evidence. */
std::vector<FileFrame> file_frames(const Bytes &bytes) {
    std::vector<FileFrame> frames;
    std::size_t offset = 0;
    while (offset != bytes.size()) {
        const auto remaining = std::span(bytes).subspan(offset);
        const auto header = protocol::tmux::decode_imsg_header(remaining);
        if (!header || header->length > remaining.size())
            throw std::logic_error("file adapter emitted an incomplete stock frame");
        const auto payload = remaining.subspan(protocol::tmux::imsg_header_bytes,
                                               header->length - protocol::tmux::imsg_header_bytes);
        frames.push_back({*header, Bytes(payload.begin(), payload.end())});
        offset += header->length;
    }
    return frames;
}

/** @brief Encode one client data payload without passing a real transferred descriptor. */
Bytes file_data(const TmuxProtocolProfile &profile, std::uint32_t stream, std::string_view bytes) {
    HostPayloadWriter payload(profile);
    payload.write_u32(stream);
    payload.write_bytes(bytes);
    return payload.bytes();
}

/** @brief Encode the original errno carried by one terminal client read reply. */
Bytes file_done(const TmuxProtocolProfile &profile, std::uint32_t stream, int error = 0) {
    HostPayloadWriter payload(profile);
    payload.write_u32(stream);
    payload.write_u32(static_cast<std::uint32_t>(error));
    return payload.bytes();
}
} // namespace

/** @brief Preserve both profiles, remote paths, standard-input selection, and binary data until
 * DONE. */
TEST(ClientFileReads, ProfilesCompleteBinaryAndStdinReadsWithoutAnOpenAcknowledgement) {
    for (const auto &profile : std::array{legacy_profile, modern_profile}) {
        SCOPED_TRACE(profile.name);
        SourceFileReader reader;
        const ClientId client{11};
        ClientFileReads adapter(client);
        auto ordinary = reader.read_client(client, "/owned/commands.conf");
        auto standard_input = reader.read_client(client, "-", true);
        ASSERT_TRUE(ordinary && standard_input);
        const auto opened = adapter.advance(reader, profile);
        ASSERT_TRUE(opened);
        const auto frames = file_frames(*opened);
        ASSERT_EQ(frames.size(), 2U);
        for (std::size_t index = 0; index != frames.size(); ++index) {
            const auto &frame = frames[index];
            EXPECT_EQ(frame.header.type, protocol::tmux::message_number(TmuxMessage::read_open));
            EXPECT_FALSE(frame.header.has_descriptor);
            EXPECT_TRUE(
                protocol::tmux::validate_server_message(profile, frame.header, frame.payload));
            HostPayloadReader payload(profile, frame.payload);
            EXPECT_EQ(payload.read_u32(), index + 3U);
            EXPECT_EQ(payload.read_u32(),
                      index == 0 ? std::numeric_limits<std::uint32_t>::max() : 0U);
            ASSERT_EQ(frame.payload.back(), 0);
            const auto path_begin = frame.payload.begin() + 2 * profile.payload_abi.int_bytes;
            EXPECT_EQ(std::string(path_begin, frame.payload.end() - 1),
                      index == 0 ? "/owned/commands.conf" : "-");
        }
        const auto repeated = adapter.advance(reader, profile);
        ASSERT_TRUE(repeated);
        EXPECT_TRUE(repeated->empty());
        ASSERT_TRUE(
            adapter.receive_data(reader, file_data(profile, 3, std::string("a\0b", 3)), profile));
        ASSERT_TRUE(adapter.receive_data(reader, file_data(profile, 3, ""), profile));
        const auto incomplete = ordinary->take();
        ASSERT_TRUE(incomplete);
        EXPECT_FALSE(incomplete->has_value());
        ASSERT_TRUE(adapter.receive_data(reader, file_data(profile, 3, "tail"), profile));
        ASSERT_TRUE(adapter.receive_done(reader, file_done(profile, 3), profile));
        const auto contents = ordinary->take();
        ASSERT_TRUE(contents && contents->has_value());
        EXPECT_EQ(**contents, std::string("a\0btail", 7));
        ASSERT_TRUE(adapter.receive_data(reader, file_data(profile, 4, "stdin"), profile));
        ASSERT_TRUE(adapter.receive_done(reader, file_done(profile, 4), profile));
        const auto input = standard_input->take();
        ASSERT_TRUE(input && input->has_value());
        EXPECT_EQ(**input, "stdin");
        const auto completed = adapter.advance(reader, profile);
        ASSERT_TRUE(completed);
        EXPECT_TRUE(completed->empty());
    }
}

/** @brief Keep remote errno distinct from locally cancelled reads whose DONE carries zero. */
TEST(ClientFileReads, CancellationSendsOnceAndPreservesTheLocalReason) {
    SourceFileReader reader;
    const ClientId client{12};
    ClientFileReads adapter(client);
    auto missing = reader.read_client(client, "/owned/missing.conf");
    auto cancelled = reader.read_client(client, "-", true);
    ASSERT_TRUE(missing && cancelled);
    ASSERT_TRUE(adapter.advance(reader, modern_profile));
    ASSERT_TRUE(adapter.receive_done(reader, file_done(modern_profile, 3, ENOENT), modern_profile));
    const auto failure = missing->take();
    ASSERT_FALSE(failure);
    EXPECT_EQ(failure.error().code, TmuxErrorCode::not_found);
    cancelled->cancel();
    const auto cancellation = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(cancellation);
    const auto frames = file_frames(*cancellation);
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames.front().header.type, protocol::tmux::message_number(TmuxMessage::read_cancel));
    HostPayloadReader payload(modern_profile, frames.front().payload);
    EXPECT_EQ(payload.read_u32(), 4U);
    payload.require_end();
    const auto repeated = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(repeated);
    EXPECT_TRUE(repeated->empty());
    ASSERT_TRUE(adapter.receive_data(reader, file_data(modern_profile, 4, "late"), modern_profile));
    ASSERT_TRUE(adapter.receive_done(reader, file_done(modern_profile, 4), modern_profile));
    const auto reason = cancelled->take();
    ASSERT_FALSE(reason);
    EXPECT_EQ(reason.error().code, TmuxErrorCode::cancelled);
    const auto finished = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(finished);
    EXPECT_TRUE(finished->empty());
}

/** @brief Ignore retired issued streams without accepting never-issued identities or malformed
 * DONE. */
TEST(ClientFileReads, LateRepliesCannotCancelCompletedOrUnissuedStreams) {
    SourceFileReader reader;
    const ClientId client{13};
    ClientFileReads adapter(client);
    auto read = reader.read_client(client, "/owned/finished.conf");
    ASSERT_TRUE(read);
    ASSERT_TRUE(adapter.advance(reader, legacy_profile));
    ASSERT_TRUE(adapter.receive_done(reader, file_done(legacy_profile, 3), legacy_profile));
    const auto completed = read->take();
    ASSERT_TRUE(completed && completed->has_value());
    read->cancel();
    ASSERT_TRUE(adapter.receive_data(reader, file_data(legacy_profile, 3, "late"), legacy_profile));
    ASSERT_TRUE(adapter.receive_done(reader, file_done(legacy_profile, 3, EIO), legacy_profile));
    for (const auto stream : {0U, 1U, 2U, 4U}) {
        const auto unknown =
            adapter.receive_done(reader, file_done(legacy_profile, stream), legacy_profile);
        ASSERT_FALSE(unknown);
        EXPECT_EQ(unknown.error().code, TmuxErrorCode::protocol);
    }
    const auto unknown_data =
        adapter.receive_data(reader, file_data(legacy_profile, 4, "unissued"), legacy_profile);
    ASSERT_FALSE(unknown_data);
    EXPECT_EQ(unknown_data.error().code, TmuxErrorCode::protocol);
    const auto truncated_data = adapter.receive_data(reader, Bytes{3, 0, 0}, legacy_profile);
    ASSERT_FALSE(truncated_data);
    EXPECT_EQ(truncated_data.error().code, TmuxErrorCode::protocol);
    const auto negative_errno =
        adapter.receive_done(reader, file_done(legacy_profile, 3, -1), legacy_profile);
    ASSERT_FALSE(negative_errno);
    EXPECT_EQ(negative_errno.error().code, TmuxErrorCode::protocol);
    const auto malformed = adapter.receive_done(reader, Bytes{3, 0, 0, 0}, legacy_profile);
    ASSERT_FALSE(malformed);
    EXPECT_EQ(malformed.error().code, TmuxErrorCode::protocol);
    const auto no_cancel = adapter.advance(reader, legacy_profile);
    ASSERT_TRUE(no_cancel);
    EXPECT_TRUE(no_cancel->empty());
}

/** @brief Bound retained file bytes, cancel oversized traffic, and preserve backpressure after
 * DONE. */
TEST(ClientFileReads, OversizedFilesFailLocallyWhileTheirTransportDrains) {
    SourceFileReader reader;
    const ClientId client{14};
    ClientFileReads adapter(client);
    auto read = reader.read_client(client, "/owned/large.conf");
    ASSERT_TRUE(read);
    ASSERT_TRUE(adapter.advance(reader, modern_profile));
    const std::string block(8192, 'x');
    for (std::size_t count = 0; count != configuration::source_file_byte_limit / block.size();
         ++count)
        ASSERT_TRUE(
            adapter.receive_data(reader, file_data(modern_profile, 3, block), modern_profile));
    ASSERT_TRUE(adapter.receive_data(reader, file_data(modern_profile, 3, "x"), modern_profile));
    const auto cancellation = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(cancellation);
    const auto frames = file_frames(*cancellation);
    ASSERT_EQ(frames.size(), 1U);
    EXPECT_EQ(frames.front().header.type, protocol::tmux::message_number(TmuxMessage::read_cancel));
    ASSERT_TRUE(
        adapter.receive_data(reader, file_data(modern_profile, 3, "discard"), modern_profile));
    ASSERT_TRUE(adapter.receive_done(reader, file_done(modern_profile, 3), modern_profile));
    const auto reason = read->take();
    ASSERT_FALSE(reason);
    EXPECT_EQ(reason.error().code, TmuxErrorCode::backpressure);
}

/** @brief Keep cancelled opened reads bounded until DONE releases their actual remote ownership. */
TEST(ClientFileReads, CancelledTransportSlotsRequireDoneBeforeReplacement) {
    SourceFileReader reader;
    const ClientId client{15};
    ClientFileReads adapter(client);
    std::vector<configuration::SourceFileRead> reads;
    for (std::size_t index = 0; index != configuration::source_file_read_limit; ++index) {
        auto read = reader.read_client(client, "/owned/" + std::to_string(index));
        ASSERT_TRUE(read);
        reads.push_back(std::move(*read));
    }
    const auto opened = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(opened);
    ASSERT_EQ(file_frames(*opened).size(), configuration::source_file_read_limit);
    for (auto &read : reads) {
        read.cancel();
        const auto cancelled = read.take();
        ASSERT_FALSE(cancelled);
        EXPECT_EQ(cancelled.error().code, TmuxErrorCode::cancelled);
    }
    const auto cancelled = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(cancelled);
    ASSERT_EQ(file_frames(*cancelled).size(), configuration::source_file_read_limit);
    const auto blocked = reader.read_client(client, "/owned/blocked");
    ASSERT_FALSE(blocked);
    EXPECT_EQ(blocked.error().code, TmuxErrorCode::backpressure);
    ASSERT_TRUE(adapter.receive_done(reader, file_done(modern_profile, 3), modern_profile));
    auto replacement = reader.read_client(client, "/owned/replacement");
    ASSERT_TRUE(replacement);
    const auto next = adapter.advance(reader, modern_profile);
    ASSERT_TRUE(next);
    const auto frames = file_frames(*next);
    ASSERT_EQ(frames.size(), 1U);
    HostPayloadReader payload(modern_profile, frames.front().payload);
    EXPECT_EQ(payload.read_u32(), configuration::source_file_read_limit + 3U);
    adapter.close(reader);
}

/** @brief Close only this client's issued and unissued reads without affecting another client's
 * data. */
TEST(ClientFileReads, DisconnectCancelsOnlyItsOwnClientRequests) {
    SourceFileReader reader;
    const ClientId first_client{16};
    const ClientId second_client{17};
    ClientFileReads first(first_client);
    ClientFileReads second(second_client);
    auto issued = reader.read_client(first_client, "/owned/issued");
    auto retained = reader.read_client(second_client, "/owned/retained");
    ASSERT_TRUE(issued && retained);
    ASSERT_TRUE(first.advance(reader, legacy_profile));
    auto unissued = reader.read_client(first_client, "/owned/unissued");
    ASSERT_TRUE(unissued);
    first.close(reader);
    first.close(reader);
    const auto issued_result = issued->take();
    const auto unissued_result = unissued->take();
    ASSERT_FALSE(issued_result);
    ASSERT_FALSE(unissued_result);
    EXPECT_EQ(issued_result.error().code, TmuxErrorCode::closed);
    EXPECT_EQ(unissued_result.error().code, TmuxErrorCode::closed);
    ASSERT_TRUE(second.advance(reader, legacy_profile));
    ASSERT_TRUE(
        second.receive_data(reader, file_data(legacy_profile, 3, "retained"), legacy_profile));
    ASSERT_TRUE(second.receive_done(reader, file_done(legacy_profile, 3), legacy_profile));
    const auto contents = retained->take();
    ASSERT_TRUE(contents && contents->has_value());
    EXPECT_EQ(**contents, "retained");
}
} // namespace tmux_cxx
