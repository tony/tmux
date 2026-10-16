#include "protocol/tmux/interactive_client_protocol.hpp"

#include "protocol/tmux/payload_codec.hpp"

#include <array>
#include <cerrno>
#include <gtest/gtest.h>

namespace tmux_cxx::protocol::tmux {
namespace {
const std::array<std::string, 3> attach_arguments{"attach-session", "-t", "session"};
///< One explicit attachment request without command grammar or server startup.

/** @brief Encode an ordinary output stream's declaration under the selected host ABI. */
Bytes stream_open(const TmuxProtocolProfile &profile, std::uint32_t stream,
                  std::uint32_t descriptor) {
    HostPayloadWriter writer(profile);
    writer.write_u32(stream);
    writer.write_u32(descriptor);
    writer.write_u32(0);
    return encode_imsg(message_number(TmuxMessage::write_open), writer.bytes(), profile);
}

/** @brief Encode arbitrary output bytes without applying text or terminal transformations. */
Bytes stream_data(const TmuxProtocolProfile &profile, std::uint32_t stream,
                  std::span<const std::uint8_t> bytes) {
    HostPayloadWriter writer(profile);
    writer.write_u32(stream);
    auto payload = writer.bytes();
    payload.insert(payload.end(), bytes.begin(), bytes.end());
    return encode_imsg(message_number(TmuxMessage::write_data), payload, profile);
}
} // namespace

/** @brief Both profiles retain terminal identification bytes and change READY into one RESIZE. */
TEST(InteractiveClientProtocol, IdentificationAndReadyFollowSelectedProfile) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        SCOPED_TRACE(profile.name);
        InteractiveClientProtocol client(profile);
        EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::before_begin);
        StockClientIdentification identification;
        identification.client_flags = 0x10000;
        identification.terminal_type = "xterm-256color";
        identification.tty_name = "/dev/pts/owned";
        identification.terminal_capabilities = {"clear=\033[H\033[2J"};
        identification.environment = {"TERM=xterm-256color"};
        auto frames = client.begin(identification, attach_arguments);
        ASSERT_TRUE(frames);
        EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::awaiting);
        EXPECT_EQ(client.client_flags(), 0x10000U);
        ASSERT_EQ(frames->size(), profile.identification.sequence.size() + 1U);
        EXPECT_EQ(frames->front().bytes,
                  encode_imsg(message_number(profile.identification.sequence.front().message),
                              profile.layout == ImsgHeaderLayout::length16_flags16
                                  ? Bytes{0, 0, 1, 0}
                                  : Bytes{0, 0, 1, 0, 0, 0, 0, 0},
                              profile));
        EXPECT_EQ((*frames)[6].bytes, encode_imsg(message_number(TmuxMessage::identify_terminfo),
                                                  Bytes{'c', 'l', 'e', 'a', 'r', '=', 0x1b, '[',
                                                        'H', 0x1b, '[', '2', 'J', 0},
                                                  profile));
        EXPECT_EQ((*frames)[7].descriptor, StockClientDescriptor::standard_input);
        EXPECT_EQ((*frames)[8].descriptor, StockClientDescriptor::standard_output);
        EXPECT_FALSE(client.begin(identification, attach_arguments));
        const auto ready = encode_imsg(message_number(TmuxMessage::ready), {}, profile);
        auto prefix = client.receive_server_traffic(std::span(ready).first(7));
        ASSERT_TRUE(prefix);
        EXPECT_TRUE(prefix->client_replies.empty());
        EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::awaiting);
        auto attached = client.receive_server_traffic(std::span(ready).subspan(7));
        ASSERT_TRUE(attached);
        ASSERT_EQ(attached->client_replies.size(), 1U);
        EXPECT_EQ(attached->client_replies.front().bytes,
                  encode_imsg(message_number(TmuxMessage::resize), {}, profile));
        EXPECT_FALSE(attached->completed_exit);
        EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::attached);
        EXPECT_FALSE(client.receive_server_traffic(ready));
    }
}

/** @brief Pre-attachment output preserves stdout/stderr interleaving before a direct command exit.
 */
TEST(InteractiveClientProtocol, OutputOrderingAndPreattachmentExitStaySeparate) {
    InteractiveClientProtocol client(legacy_profile);
    ASSERT_TRUE(client.begin({}, attach_arguments));
    for (const auto stream : {1U, 2U}) {
        auto opened = client.receive_server_traffic(stream_open(legacy_profile, stream, stream));
        ASSERT_TRUE(opened);
        ASSERT_EQ(opened->client_replies.size(), 1U);
        HostPayloadReader reply(legacy_profile,
                                std::span(opened->client_replies.front().bytes).subspan(16));
        EXPECT_EQ(reply.read_u32(), stream);
        EXPECT_EQ(reply.read_u32(), 0U);
        reply.require_end();
    }
    const auto first = stream_data(legacy_profile, 1, Bytes{'a', 0xff});
    const auto second = stream_data(legacy_profile, 2, Bytes{'b'});
    const auto third = stream_data(legacy_profile, 1, Bytes{'c'});
    auto joined = first;
    joined.insert(joined.end(), second.begin(), second.end());
    joined.insert(joined.end(), third.begin(), third.end());
    auto output = client.receive_server_traffic(joined);
    ASSERT_TRUE(output);
    ASSERT_EQ(output->output.size(), 3U);
    EXPECT_EQ(output->output[0].destination,
              InteractiveClientProtocol::OutputDestination::standard_output);
    EXPECT_EQ(output->output[0].bytes, (Bytes{'a', 0xff}));
    EXPECT_EQ(output->output[1].destination,
              InteractiveClientProtocol::OutputDestination::standard_error);
    EXPECT_EQ(output->output[1].bytes, (Bytes{'b'}));
    EXPECT_EQ(output->output[2].bytes, (Bytes{'c'}));
    HostPayloadWriter status(legacy_profile);
    status.write_u32(7);
    status.write_c_string("attachment rejected");
    const auto exited = client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::exit), status.bytes(), legacy_profile));
    ASSERT_TRUE(exited && exited->completed_exit);
    EXPECT_EQ(exited->completed_exit->status, 7);
    EXPECT_EQ(exited->completed_exit->reason, "attachment rejected");
    EXPECT_TRUE(exited->client_replies.empty());
    EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::finished);
}

/** @brief Attached detach, exit, and shutdown await EXITED rather than completing prematurely. */
TEST(InteractiveClientProtocol, AttachedDepartureWaitsForTerminalRestoration) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const auto message : {TmuxMessage::detach, TmuxMessage::detachkill, TmuxMessage::exit,
                                   TmuxMessage::shutdown}) {
            SCOPED_TRACE(message_number(message));
            InteractiveClientProtocol client(profile);
            ASSERT_TRUE(client.begin({}, attach_arguments));
            ASSERT_TRUE(client.receive_server_traffic(
                encode_imsg(message_number(TmuxMessage::ready), {}, profile)));
            HostPayloadWriter payload(profile);
            if (message == TmuxMessage::detach || message == TmuxMessage::detachkill)
                payload.write_c_string("session");
            else if (message == TmuxMessage::exit)
                payload.write_u32(7);
            auto departure = client.receive_server_traffic(
                encode_imsg(message_number(message), payload.bytes(), profile));
            ASSERT_TRUE(departure);
            EXPECT_FALSE(departure->completed_exit);
            ASSERT_EQ(departure->client_replies.size(), 1U);
            EXPECT_EQ(departure->client_replies.front().bytes,
                      encode_imsg(message_number(TmuxMessage::exiting), {}, profile));
            EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::exiting);
            const auto repeated = client.request_exit();
            ASSERT_TRUE(repeated);
            EXPECT_TRUE(repeated->empty());
            auto acknowledged = client.receive_server_traffic(
                encode_imsg(message_number(TmuxMessage::exited), {}, profile));
            ASSERT_TRUE(acknowledged && acknowledged->completed_exit);
            EXPECT_EQ(acknowledged->completed_exit->status, message == TmuxMessage::exit       ? 7
                                                            : message == TmuxMessage::shutdown ? 1
                                                                                               : 0);
            if (message == TmuxMessage::exit)
                EXPECT_EQ(acknowledged->completed_exit->reason, "exited");
            EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::finished);
        }
    }
}

/** @brief Flags remain full-width and job-control messages request process actions without IO. */
TEST(InteractiveClientProtocol, SuspensionResumeResizeAndLocalExitAreExplicit) {
    InteractiveClientProtocol client(modern_profile);
    ASSERT_TRUE(client.begin({}, attach_arguments));
    HostPayloadWriter flags(modern_profile);
    flags.write_u64(0x8000010000ULL);
    ASSERT_TRUE(client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::flags), flags.bytes(), modern_profile)));
    EXPECT_EQ(client.client_flags(), 0x8000010000ULL);
    ASSERT_TRUE(client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::ready), {}, modern_profile)));
    const auto suspended = client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::suspend), {}, modern_profile));
    ASSERT_TRUE(suspended);
    EXPECT_TRUE(suspended->suspension_requested);
    EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::suspended);
    const auto resumed = client.resume();
    ASSERT_TRUE(resumed && resumed->size() == 1U);
    EXPECT_EQ(resumed->front().bytes,
              encode_imsg(message_number(TmuxMessage::wakeup), {}, modern_profile));
    EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::attached);
    const auto resized = client.resize();
    ASSERT_TRUE(resized && resized->size() == 1U);
    EXPECT_EQ(resized->front().bytes,
              encode_imsg(message_number(TmuxMessage::resize), {}, modern_profile));
    const auto exiting = client.request_exit();
    ASSERT_TRUE(exiting && exiting->size() == 1U);
    EXPECT_EQ(exiting->front().bytes,
              encode_imsg(message_number(TmuxMessage::exiting), {}, modern_profile));
    const auto finished = client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::exited), {}, modern_profile));
    ASSERT_TRUE(finished && finished->completed_exit);
    EXPECT_EQ(finished->completed_exit->status, 1);
}

/** @brief Retain early termination until attachment restoration or command completion is
 * acknowledged.
 */
TEST(InteractiveClientProtocol, EarlyTerminationWaitsForServerOwnership) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const bool attaches : {false, true}) {
            InteractiveClientProtocol client(profile);
            ASSERT_TRUE(client.begin({}, attach_arguments));
            for (int repeat = 0; repeat < 2; ++repeat) {
                const auto requested = client.request_exit();
                ASSERT_TRUE(requested);
                EXPECT_TRUE(requested->empty());
                EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::awaiting);
            }
            if (attaches) {
                const auto ready = client.receive_server_traffic(
                    encode_imsg(message_number(TmuxMessage::ready), {}, profile));
                ASSERT_TRUE(ready);
                EXPECT_TRUE(ready->attachment_started);
                EXPECT_FALSE(ready->completed_exit);
                ASSERT_EQ(ready->client_replies.size(), 1U);
                EXPECT_EQ(ready->client_replies.front().bytes,
                          encode_imsg(message_number(TmuxMessage::exiting), {}, profile));
                EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::exiting);
            }
            const auto completed = client.receive_server_traffic(encode_imsg(
                message_number(attaches ? TmuxMessage::exited : TmuxMessage::exit), {}, profile));
            ASSERT_TRUE(completed && completed->completed_exit);
            EXPECT_EQ(completed->completed_exit->status, 1);
            EXPECT_EQ(completed->completed_exit->reason, "terminated");
            EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::finished);
        }
    }
}

/** @brief Crossing server departures retain one cancellation handshake without suspension or early
 * completion. */
TEST(InteractiveClientProtocol, CrossingDeparturesRetainPendingExit) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const auto message : {TmuxMessage::exit, TmuxMessage::shutdown, TmuxMessage::detach,
                                   TmuxMessage::detachkill, TmuxMessage::suspend}) {
            InteractiveClientProtocol client(profile);
            ASSERT_TRUE(client.begin({}, attach_arguments));
            ASSERT_TRUE(client.request_exit());
            auto traffic = encode_imsg(message_number(TmuxMessage::ready), {}, profile);
            const auto payload =
                message == TmuxMessage::detach || message == TmuxMessage::detachkill ? Bytes{'s', 0}
                                                                                     : Bytes{};
            const auto departure = encode_imsg(message_number(message), payload, profile);
            traffic.insert(traffic.end(), departure.begin(), departure.end());
            const auto received = client.receive_server_traffic(traffic);
            ASSERT_TRUE(received) << received.error().message;
            ASSERT_EQ(received->client_replies.size(), 1U);
            EXPECT_EQ(received->client_replies.front().bytes,
                      encode_imsg(message_number(TmuxMessage::exiting), {}, profile));
            EXPECT_FALSE(received->suspension_requested || received->completed_exit);
            const auto repeated = client.receive_server_traffic(departure);
            ASSERT_TRUE(repeated);
            EXPECT_TRUE(repeated->client_replies.empty());
            EXPECT_FALSE(repeated->suspension_requested || repeated->completed_exit);
            const auto acknowledged = client.receive_server_traffic(
                encode_imsg(message_number(TmuxMessage::exited), {}, profile));
            ASSERT_TRUE(acknowledged && acknowledged->completed_exit);
            EXPECT_EQ(acknowledged->completed_exit->status, 1);
            EXPECT_EQ(acknowledged->completed_exit->reason, "terminated");
        }
    }
}

/** @brief Refuse arbitrary server file writes and bound cumulative output across readiness turns.
 */
TEST(InteractiveClientProtocol, StreamAdmissionAndCumulativeOutputAreBounded) {
    InteractiveClientProtocol client(legacy_profile);
    ASSERT_TRUE(client.begin({}, attach_arguments));
    auto rejected = client.receive_server_traffic(stream_open(legacy_profile, 3, 3));
    ASSERT_TRUE(rejected && rejected->client_replies.size() == 1U);
    HostPayloadReader rejection(legacy_profile,
                                std::span(rejected->client_replies.front().bytes).subspan(16));
    EXPECT_EQ(rejection.read_u32(), 3U);
    EXPECT_EQ(rejection.read_u32(), static_cast<unsigned>(ENOTSUP));
    ASSERT_TRUE(client.receive_server_traffic(stream_open(legacy_profile, 1, 1)));
    const auto chunk = stream_data(legacy_profile, 1, Bytes(16364, 'x'));
    for (unsigned index = 0; index < 64; ++index) {
        const auto accepted = client.receive_server_traffic(chunk);
        ASSERT_TRUE(accepted);
        ASSERT_EQ(accepted->output.size(), 1U);
    }
    EXPECT_FALSE(client.receive_server_traffic(chunk));
}

/** @brief Reject illegal phase transitions, descriptor-bearing messages, and malformed payloads.
 */
TEST(InteractiveClientProtocol, InvalidServerTrafficCannotAdvanceAttachment) {
    const auto ready = encode_imsg(message_number(TmuxMessage::ready), {}, legacy_profile);
    InteractiveClientProtocol unstarted(legacy_profile);
    EXPECT_FALSE(unstarted.receive_server_traffic(ready));
    EXPECT_FALSE(unstarted.request_exit());
    InteractiveClientProtocol client(legacy_profile);
    ASSERT_TRUE(client.begin({}, attach_arguments));
    EXPECT_FALSE(client.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::ready), Bytes{1}, legacy_profile)));
    EXPECT_EQ(client.phase(), InteractiveClientProtocol::Phase::awaiting);
    InteractiveClientProtocol wrong_phase(legacy_profile);
    ASSERT_TRUE(wrong_phase.begin({}, attach_arguments));
    EXPECT_FALSE(wrong_phase.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::exited), {}, legacy_profile)));
    InteractiveClientProtocol descriptors(legacy_profile);
    ASSERT_TRUE(descriptors.begin({}, attach_arguments));
    EXPECT_FALSE(descriptors.receive_server_traffic(encode_imsg(
        message_number(TmuxMessage::ready), {}, legacy_profile, DescriptorTransfer::follows)));
    InteractiveClientProtocol excessive(legacy_profile);
    ASSERT_TRUE(excessive.begin({}, attach_arguments));
    EXPECT_FALSE(excessive.receive_server_traffic(Bytes(81921, 0)));
}
} // namespace tmux_cxx::protocol::tmux
