#include "connection/native_request_transport.hpp"
#include "pane/copy_mode_native_codec.hpp"
#include "platform/posix/owned_fd.hpp"
#include "protocol/native/handshake.hpp"
#include "protocol/native/operation_registry.hpp"
#include "protocol/native/reply_envelope.hpp"
#include "protocol/native/server_request.hpp"
#include "protocol/native/session_event_codec.hpp"
#include "text/utf8.hpp"
#include <tmux_cxx/pane/copy_mode_source.hpp>
#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/create_session.hpp>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <future>
#include <gtest/gtest.h>
#include <poll.h>
#include <semaphore>
#include <stop_token>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace tmux_cxx {
namespace native = protocol::native;
namespace {
/** @brief Remove one test-owned Unix socket after its listener closes. */
struct OwnedSocketPath {
    /** @brief Unlink only the path created by this test process. */
    ~OwnedSocketPath() { (void)::unlink(value.c_str()); }
    std::string value; ///< Unique native endpoint owned by this test.
};

/** @brief Construct one owned mode observation with nontrivial coordinates and source evidence. */
CopyModeSnapshot copy_source_snapshot(CopyModeSource source) {
    return {std::string(32, 'a'), PaneId{7}, 0xfedcba9876543210ULL,
            CopyModeStateSnapshot{3,
                                  4,
                                  5,
                                  2,
                                  {3, 2},
                                  CopySelectionSnapshot{{2, 1}, {3, 2}},
                                  std::move(source),
                                  WindowModeKeys::vi,
                                  WindowModeKeys::emacs,
                                  {"abcd", "次", ""}}};
}

/** @brief Encode the common positional prefix independently of source-specific native payloads. */
native::NativePayloadWriter copy_source_wire_prefix() {
    native::NativePayloadWriter writer;
    writer.string(std::string(32, 'a'));
    writer.u64(7);
    writer.u64(0xfedcba9876543210ULL);
    writer.u16(1);
    for (const auto value : {3U, 4U, 5U, 2U, 3U, 2U})
        writer.u32(value);
    return writer;
}

/** @brief Build the declared wire-two source body without using the production snapshot encoder. */
native::Bytes copy_source_wire(CopyModeSource source) {
    auto writer = copy_source_wire_prefix();
    std::visit(
        /** @brief Encode only the concrete source's declared fields and closed wire tag. */
        [&writer]<class Source>(const Source &value) {
            if constexpr (std::same_as<Source, ProgramHistorySource>) {
                writer.u16(0);
                writer.u64(value.revision);
                writer.u32(value.history_lines);
                writer.u16(value.alternate_screen ? 1 : 0);
                writer.u16(value.complete ? 1 : 0);
                writer.u16(value.history_gap ? 1 : 0);
            } else {
                writer.u16(1);
                writer.u64(value.revision);
                writer.u16(value.complete ? 1 : 0);
                writer.u16(value.prefix_discarded ? 1 : 0);
            }
        },
        source);
    writer.u32(std::to_underlying(WindowModeKeys::vi));
    writer.u32(std::to_underlying(WindowModeKeys::emacs));
    writer.u16(1);
    for (const auto value : {2U, 1U, 3U, 2U})
        writer.u32(value);
    for (const auto line : {"abcd", "次", ""})
        writer.string(line);
    return std::move(writer.bytes);
}

/** @brief Decode one complete operation body, matching the native adapter's trailing-byte check. */
CopyModeSnapshot read_copy_source_body(std::span<const std::uint8_t> bytes) {
    native::NativePayloadReader reader(bytes);
    auto snapshot = native::read_copy_mode_snapshot(reader);
    reader.require_end();
    return snapshot;
}
} // namespace

/** @brief Both source alternatives retain their own fields and the snapshot's geometry and owner.
 */
TEST(NativeProtocol, CopySourceVariantsPreserveExactWireAndObservation) {
    const std::array<CopyModeSource, 4> sources{
        ProgramHistorySource{0xfedcba9876543210ULL, 2, false, true, true},
        ProgramHistorySource{0, 0, true, false, false},
        ProgramHistorySource{42, 0, false, false, true},
        CommandOutputSource{0xfedcba9876543210ULL, false, true}};
    for (const auto &source : sources) {
        SCOPED_TRACE(source.index());
        const auto expected = copy_source_snapshot(source);
        native::NativePayloadWriter encoded;
        native::write_copy_mode_snapshot(encoded, expected);
        EXPECT_EQ(encoded.bytes, copy_source_wire(source));
        const auto copied = read_copy_source_body(copy_source_wire(source));
        EXPECT_EQ(copied.server_instance, expected.server_instance);
        EXPECT_EQ(copied.pane, expected.pane);
        EXPECT_EQ(copied.display_revision, expected.display_revision);
        ASSERT_TRUE(copied.mode);
        EXPECT_EQ(copied.mode->source, source);
        EXPECT_EQ(copied.mode->rows, 3U);
        EXPECT_EQ(copied.mode->columns, 4U);
        EXPECT_EQ(copied.mode->backing_lines, 5U);
        EXPECT_EQ(copied.mode->viewport_top, 2U);
        EXPECT_EQ(copied.mode->cursor, (CopyPosition{3, 2}));
        ASSERT_TRUE(copied.mode->selection);
        EXPECT_EQ(copied.mode->selection->anchor, (CopyPosition{2, 1}));
        EXPECT_EQ(copied.mode->selection->end, copied.mode->cursor);
        EXPECT_EQ(copied.mode->mode_keys, WindowModeKeys::vi);
        EXPECT_EQ(copied.mode->highlight_keys, WindowModeKeys::emacs);
        EXPECT_EQ(copied.mode->lines, expected.mode->lines);
    }
}

/** @brief Source decoding rejects unknown tags, nonboolean flags, incomplete bodies and trailing
 * bytes. */
TEST(NativeProtocol, CopySourcesRejectMalformedWireBodies) {
    const auto source_offset = copy_source_wire_prefix().bytes.size();
    for (const auto &source : {CopyModeSource{ProgramHistorySource{8, 2, false, true, true}},
                               CopyModeSource{CommandOutputSource{9, true, false}}}) {
        const auto valid = copy_source_wire(source);
        for (const auto tag : {2U, 65535U}) {
            auto unknown = valid;
            unknown[source_offset] = static_cast<std::uint8_t>(tag);
            unknown[source_offset + 1] = static_cast<std::uint8_t>(tag >> 8);
            EXPECT_THROW((void)read_copy_source_body(unknown), std::invalid_argument);
        }
        const bool program = std::holds_alternative<ProgramHistorySource>(source);
        const auto first_boolean = source_offset + 2 + 8 + (program ? 4 : 0);
        for (std::size_t flag = 0; flag < (program ? 3U : 2U); ++flag) {
            auto invalid = valid;
            invalid[first_boolean + flag * 2] = 2;
            EXPECT_THROW((void)read_copy_source_body(invalid), std::invalid_argument);
        }
        for (std::size_t size = 0; size < valid.size(); ++size)
            EXPECT_THROW((void)read_copy_source_body(std::span(valid).first(size)),
                         std::invalid_argument);
        auto trailing = valid;
        trailing.push_back(0);
        EXPECT_THROW((void)read_copy_source_body(trailing), std::invalid_argument);
    }
}

/** @brief Program-only invariants reject impossible evidence before encoding or publishing a
 * snapshot. */
TEST(NativeProtocol, CopyProgramSourceRejectsImpossibleHistory) {
    for (const auto source : {ProgramHistorySource{1, 1001, false, true, false},
                              ProgramHistorySource{1, 1, true, true, false},
                              ProgramHistorySource{1, 0, true, true, true}}) {
        native::NativePayloadWriter writer;
        EXPECT_THROW(native::write_copy_mode_snapshot(writer, copy_source_snapshot(source)),
                     std::invalid_argument);
        EXPECT_THROW((void)read_copy_source_body(copy_source_wire(source)), std::invalid_argument);
    }
}

/** @brief Native wire one rejects in both peer directions before effects; stock imsg stays eight.
 */
TEST(NativeProtocol, WireTwoRejectsLegacyPeerRequestsAndReplies) {
    ASSERT_EQ(native::protocol_version, 2);
    Server server;
    native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<CreateSession>());
    auto catalog = std::move(operations).freeze();
    ASSERT_TRUE(catalog);
    const auto old_request = native::invoke_request(native::handshake_request(1), server, *catalog);
    ASSERT_FALSE(old_request);
    EXPECT_EQ(old_request.error().code, TmuxErrorCode::protocol);
    EXPECT_EQ(old_request.error().message, "no mutually supported native version");
    auto old_reply = native::encode_handshake(std::array{CreateSession::description});
    old_reply[0] = 1;
    const auto old_advertisement = native::decode_handshake(old_reply);
    ASSERT_FALSE(old_advertisement);
    EXPECT_EQ(old_advertisement.error().code, TmuxErrorCode::protocol);
    EXPECT_EQ(old_advertisement.error().message, "unsupported native negotiation declaration");
    for (const auto &payload : {native::handshake_request(1).payload, old_reply}) {
        auto legacy_frame = native::frame(native::handshake_description.id, payload);
        legacy_frame[4] = 1;
        const auto rejected = native::decode(legacy_frame);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::protocol);
        EXPECT_EQ(rejected.error().message, "unsupported native protocol version");
    }
    EXPECT_TRUE(server.sessions().empty());
    EXPECT_EQ(protocol::tmux::legacy_profile.protocol_version, 8);
    EXPECT_EQ(protocol::tmux::modern_profile.protocol_version, 8);
}

/** @brief Preserve positive submillisecond deadlines while rejecting expired or cancelled socket
 * readiness. */
TEST(NativeProtocol, SocketReadinessPreservesSubmillisecondDeadline) {
    std::array<int, 2> descriptors{};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors.data()), 0);
    posix::OwnedFd reader(descriptors[0]);
    posix::OwnedFd writer(descriptors[1]);
    const std::uint8_t byte = 1;
    ASSERT_EQ(::send(writer.get(), &byte, sizeof(byte), MSG_NOSIGNAL), 1);
    EXPECT_TRUE(await_native_request_socket(
        reader.get(), POLLIN, native::Clock::now() + std::chrono::microseconds(900), {}));
    const auto expired = await_native_request_socket(
        reader.get(), POLLIN, native::Clock::now() - std::chrono::nanoseconds(1), {});
    ASSERT_FALSE(expired);
    EXPECT_EQ(expired.error().code, TmuxErrorCode::timeout);
    std::stop_source cancelled;
    cancelled.request_stop();
    const auto stopped = await_native_request_socket(
        reader.get(), POLLIN, native::Clock::now() - std::chrono::nanoseconds(1),
        cancelled.get_token());
    ASSERT_FALSE(stopped);
    EXPECT_EQ(stopped.error().code, TmuxErrorCode::cancelled);
}
/** @brief Native envelopes own successful bytes and retain declared failures with validated server
 * ownership. */
TEST(NativeProtocol, ReplyEnvelopePreservesResultOwnership) {
    const std::string instance(32, 'a');
    auto bytes = native::encode_reply_envelope(instance, native::Bytes{0, 255});
    auto success = native::decode_reply_envelope(bytes);
    ASSERT_TRUE(success);
    ASSERT_TRUE(success->operation_result);
    bytes.back() = 0;
    EXPECT_EQ(*success->operation_result, (native::Bytes{0, 255}));
    EXPECT_EQ(success->server_instance, instance);
    bytes = native::encode_reply_envelope(
        instance, std::unexpected(TmuxError{TmuxErrorCode::not_found, "missing pane"}));
    auto failure = native::decode_reply_envelope(bytes);
    ASSERT_TRUE(failure);
    ASSERT_FALSE(failure->operation_result);
    EXPECT_EQ(failure->operation_result.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(failure->operation_result.error().server_instance, instance);
    bytes.push_back(0);
    EXPECT_FALSE(native::decode_reply_envelope(bytes));
    EXPECT_THROW(native::encode_reply_envelope("", native::Bytes{}), std::invalid_argument);
}
/** @brief Native negotiation describes the frozen catalog before any session effects. */
TEST(NativeProtocol, HandshakeDeclaresVersionCapabilitiesAndOperations) {
    Server server;
    native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<CreateSession>());
    auto catalog = std::move(operations).freeze();
    ASSERT_TRUE(catalog);
    auto request = native::handshake_request(native::protocol_version);
    auto reply = native::invoke_request(request, server, *catalog);
    ASSERT_TRUE(reply);
    ASSERT_TRUE(std::holds_alternative<native::Bytes>(*reply));
    auto negotiated = native::decode_handshake(std::get<native::Bytes>(*reply));
    ASSERT_TRUE(negotiated);
    EXPECT_EQ(negotiated->version, native::protocol_version);
    EXPECT_EQ(negotiated->max_payload, native::max_payload);
    ASSERT_EQ(negotiated->operations.size(), 1);
    EXPECT_EQ(negotiated->operations.front().id, CreateSession::description.id);
    EXPECT_EQ(negotiated->operations.front().name, "session.create");
    EXPECT_NE(negotiated->capabilities & CreateSession::description.required_capabilities, 0);
    EXPECT_TRUE(server.sessions().empty());
}
/** @brief Unsupported negotiation and missing server identity reject requests before mutation. */
TEST(NativeProtocol, NegotiationFailureCannotCreateSession) {
    Server server;
    native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<CreateSession>());
    auto catalog = std::move(operations).freeze();
    ASSERT_TRUE(catalog);
    auto version = native::invoke_request(native::handshake_request(65535), server, *catalog);
    ASSERT_FALSE(version);
    EXPECT_EQ(version.error().code, TmuxErrorCode::protocol);
    native::NativePayloadWriter payload;
    payload.string("");
    payload.string("forbidden");
    payload.string("/bin/cat");
    auto missing_identity = native::invoke_request(
        {CreateSession::description.id, std::move(payload.bytes)}, server, *catalog);
    ASSERT_FALSE(missing_identity);
    EXPECT_EQ(missing_identity.error().code, TmuxErrorCode::protocol);
    EXPECT_TRUE(server.sessions().empty());
}
/** @brief Handshake decoding rejects trailing bytes and undeclared capability references. */
TEST(NativeProtocol, MalformedAdvertisementIsRejected) {
    auto valid = native::encode_handshake(std::array{CreateSession::description});
    ASSERT_TRUE(native::decode_handshake(valid));
    valid.push_back(0);
    EXPECT_FALSE(native::decode_handshake(valid));
    native::NativePayloadWriter payload;
    payload.u16(native::protocol_version);
    payload.u32(native::max_payload);
    payload.u64(1ULL << 63);
    payload.u32(0);
    auto decoded = native::decode_handshake(payload.bytes);
    ASSERT_FALSE(decoded);
    EXPECT_EQ(decoded.error().code, TmuxErrorCode::protocol);
}
/** @brief Native client snapshots preserve an attached control route without terminal dimensions.
 */
TEST(NativeProtocol, AttachedControlClientHasNoTerminalDimensions) {
    native::NativePayloadWriter writer;
    writer.client({ClientId{2}, SessionId{3}, "", true, false, 0, 0, 4});
    native::NativePayloadReader reader(writer.bytes);

    const auto client = reader.client();
    EXPECT_EQ(client.id, ClientId{2});
    EXPECT_EQ(client.session, SessionId{3});
    EXPECT_TRUE(client.identified);
    EXPECT_FALSE(client.has_terminal);
    EXPECT_EQ(client.rows, 0U);
    EXPECT_EQ(client.columns, 0U);
    EXPECT_TRUE(reader.finished());
}
/** @brief Native event replies must continue the requested owner-qualified sequence exactly. */
TEST(NativeProtocol, SessionEventBatchRequiresRequestedContinuity) {
    const std::string instance(32, 'a');
    const SessionEventCursor requested{instance, 7};
    const SessionClosedEvent event{SessionId{1}, "closed", 1};
    const std::array invalid_batches{
        SessionEventBatch{{{8, event}}, {instance, 9}},
        SessionEventBatch{{{7, event}, {9, event}}, {instance, 10}},
        SessionEventBatch{{{7, event}}, {instance, 9}},
        SessionEventBatch{{}, {std::string(32, 'b'), 7}},
    };

    for (const auto &batch : invalid_batches) {
        native::NativePayloadWriter writer;
        native::write_session_event_batch(writer, batch);
        native::NativePayloadReader reader(writer.bytes);
        EXPECT_THROW((void)native::read_session_event_batch(reader, requested),
                     std::invalid_argument);
    }
}
/** @brief Cancellation interrupts an admitted native receive without becoming peer closure. */
TEST(NativeProtocol, AdmittedRequestCancellationInterruptsReceive) {
    const auto server_socket =
        std::filesystem::temp_directory_path() /
        ("tmux-cxx-cancel-" + std::to_string(static_cast<long long>(::getpid())));
    OwnedSocketPath native_socket{server_socket.string() + ".native"};
    posix::OwnedFd listener(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    ASSERT_GE(listener.get(), 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    ASSERT_LT(native_socket.value.size(), sizeof(address.sun_path));
    std::memcpy(address.sun_path, native_socket.value.c_str(), native_socket.value.size() + 1);
    ASSERT_EQ(::bind(listener.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)),
              0);
    ASSERT_EQ(::listen(listener.get(), 1), 0);

    std::promise<std::string> admission;
    auto admitted = admission.get_future();
    std::binary_semaphore close_peer(0);
    /** @brief Admit one request byte, then keep the peer open until the assertion completes. */
    auto hold_reply = [&] {
        posix::OwnedFd accepted(::accept(listener.get(), nullptr, nullptr));
        if (accepted.get() < 0) {
            const int failure = errno;
            admission.set_value(std::strerror(failure));
            return;
        }
        std::uint8_t byte = 0;
        const auto received = ::recv(accepted.get(), &byte, sizeof(byte), 0);
        if (received <= 0) {
            const int failure = errno;
            admission.set_value(received == 0 ? "request closed before admission"
                                              : std::strerror(failure));
            return;
        }
        admission.set_value({});
        close_peer.acquire();
    };
    std::jthread peer(std::move(hold_reply));

    NativeRequestTransport transport(server_socket.string());
    std::stop_source cancellation;
    std::promise<Result<native::Bytes>> completion;
    auto completed = completion.get_future();
    /** @brief Issue one request whose fake peer deliberately withholds a reply. */
    auto await_cancellation = [&] {
        completion.set_value(transport.request(
            native::OperationId{1}, {}, native::Clock::now() + std::chrono::milliseconds(750),
            cancellation.get_token()));
    };
    std::jthread requester(std::move(await_cancellation));

    ASSERT_TRUE(admitted.get().empty());
    EXPECT_TRUE(cancellation.request_stop());
    const auto readiness = completed.wait_for(std::chrono::milliseconds(250));
    close_peer.release();
    EXPECT_EQ(readiness, std::future_status::ready);
    auto result = completed.get();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, TmuxErrorCode::cancelled);
}
/** @brief Native terminal text preserves valid Unicode and rejects encodings that cannot retain the
 * declared scalar meaning. */
TEST(NativeProtocol, TerminalTextRequiresValidUtf8Scalars) {
    EXPECT_TRUE(text::valid_utf8("界\xf4\x8f\xbf\xbf"));
    for (const std::string_view invalid :
         std::array{"\xc0\x80", "\xe0\x80\x80", "\xf0\x80\x80\x80", "\xed\xa0\x80", "\xe7\x95",
                    "\x80", "\xf4\x90\x80\x80", "\xe2\x41\x41"}) {
        EXPECT_FALSE(text::valid_utf8(invalid));
    }
}
} // namespace tmux_cxx
