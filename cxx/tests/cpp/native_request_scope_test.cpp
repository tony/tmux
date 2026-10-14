#include <tmux_cxx/connection/native_request_scope.hpp>
#include <tmux_cxx/connection/server_connection.hpp>
#include <tmux_cxx/pane/operations/send_pane_input.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/create_session.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/observe_sessions.hpp>
#include <tmux_cxx/session/operations/rename_session.hpp>
#include <tmux_cxx/session/operations/wait_session_events.hpp>
#include <tmux_cxx/session/session_event_stream.hpp>

#include "connection/native_server_channel.hpp"
#include "platform/posix/owned_fd.hpp"
#include "protocol/native/operation_registry.hpp"
#include "protocol/native/reply_envelope.hpp"
#include "protocol/native/server_request.hpp"

#include <array>
#include <cstring>
#include <filesystem>
#include <future>
#include <gtest/gtest.h>
#include <poll.h>
#include <semaphore>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace tmux_cxx {
namespace native = protocol::native;
namespace {
/** @brief Remove only this test's owned socket endpoint. */
struct OwnedSocketPath {
    /** @brief Unlink the endpoint after its listening socket closes. */
    ~OwnedSocketPath() { (void)::unlink(value.c_str()); }
    std::string value; ///< Unique native endpoint owned by this fixture.
};

/** @brief Retain one accepted socket together with its complete decoded native request. */
struct AcceptedRequest {
    posix::OwnedFd socket; ///< Accepted descriptor retained through reply handling.
    native::Frame frame;   ///< Complete validated request received on this socket.
};

/** @brief Receive one bounded native request without allowing fixture cleanup to block
 * indefinitely. */
Result<AcceptedRequest> accept_request(int listener) {
    pollfd waiting{listener, POLLIN, 0};
    if (::poll(&waiting, 1, 750) <= 0) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::timeout, "fixture request was not admitted"});
    }
    posix::OwnedFd socket(::accept(listener, nullptr, nullptr));
    if (socket.get() < 0) {
        return std::unexpected(TmuxError{TmuxErrorCode::io, "fixture could not accept request"});
    }
    native::Bytes bytes;
    std::array<std::uint8_t, 4096> chunk{};
    std::size_t expected = native::header_size;
    while (bytes.size() < expected) {
        pollfd readable{socket.get(), POLLIN, 0};
        if (::poll(&readable, 1, 750) <= 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::timeout, "fixture request was truncated"});
        }
        const auto received = ::recv(socket.get(), chunk.data(), chunk.size(), 0);
        if (received <= 0) {
            return std::unexpected(TmuxError{TmuxErrorCode::io, "fixture request closed"});
        }
        bytes.insert(bytes.end(), chunk.begin(), chunk.begin() + received);
        if (bytes.size() >= native::header_size) {
            const auto size = native::frame_size(bytes);
            if (!size) {
                return std::unexpected(size.error());
            }
            expected = *size;
        }
    }
    auto frame = native::decode(bytes);
    if (!frame) {
        return std::unexpected(frame.error());
    }
    return AcceptedRequest{std::move(socket), std::move(*frame)};
}

/** @brief Send one small complete fixture reply on its accepted socket. */
bool send_reply(int socket, native::OperationId operation, Server &server,
                const native::Bytes &payload) {
    const auto reply =
        native::frame(operation, native::encode_reply_envelope(server.server_instance(), payload));
    std::size_t sent = 0;
    while (sent < reply.size()) {
        const auto count = ::send(socket, reply.data() + sent, reply.size() - sent, MSG_NOSIGNAL);
        if (count <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(count);
    }
    return true;
}
} // namespace

/** @brief Validate bounded admission deadlines and preserve cancellation independently of effect
 * observations. */
TEST(NativeRequestScope, BoundsAndCancellation) {
    EXPECT_THROW(NativeRequestScope{0}, std::invalid_argument);
    EXPECT_THROW(NativeRequestScope{901}, std::invalid_argument);
    const auto before = native::Clock::now();
    NativeRequestScope scope;
    EXPECT_GE(scope.deadline(), before + std::chrono::milliseconds(900));
    EXPECT_LE(scope.deadline(), native::Clock::now() + std::chrono::milliseconds(900));
    EXPECT_EQ(scope.effects(), NativeRequestEffects::none);
    EXPECT_FALSE(scope.stop_token().stop_requested());
    scope.cancel();
    EXPECT_TRUE(scope.stop_token().stop_requested());
    EXPECT_EQ(scope.effects(), NativeRequestEffects::none);
}

/** @brief Reject cancelled or expired scoped work before connecting or sending a mutation. */
TEST(NativeRequestScope, CancelledAndExpiredAdmissionHasNoEffects) {
    ServerConnection connection("unavailable-request-scope.sock");
    auto cancelled = std::make_shared<NativeRequestScope>();
    auto first = connection.scoped_request(cancelled);
    cancelled->cancel();
    const auto rejected = first->create_session("cancelled", "/bin/cat");
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::cancelled);
    EXPECT_EQ(cancelled->effects(), NativeRequestEffects::none);
    auto expired = std::make_shared<NativeRequestScope>(1);
    auto second = connection.scoped_request(expired);
    std::promise<void> deadline;
    EXPECT_EQ(deadline.get_future().wait_until(expired->deadline()), std::future_status::timeout);
    const auto timed_out = second->create_session("expired", "/bin/cat");
    ASSERT_FALSE(timed_out);
    EXPECT_EQ(timed_out.error().code, TmuxErrorCode::timeout);
    EXPECT_EQ(expired->effects(), NativeRequestEffects::none);
    EXPECT_TRUE(connection.observed_server_instance().empty());
}

/** @brief Closing a scoped facade cancels its request without closing sibling or parent admission.
 */
TEST(NativeRequestScope, ScopedClosePreservesParentAdmission) {
    ServerConnection connection("unavailable-request-scope.sock");
    auto first_scope = std::make_shared<NativeRequestScope>();
    auto first = connection.scoped_request(first_scope);
    auto second_scope = std::make_shared<NativeRequestScope>();
    auto second = connection.scoped_request(second_scope);
    first->close();
    EXPECT_TRUE(first_scope->stop_token().stop_requested());
    EXPECT_FALSE(second_scope->stop_token().stop_requested());
    const auto sibling = second->sessions();
    ASSERT_FALSE(sibling);
    EXPECT_EQ(sibling.error().code, TmuxErrorCode::io);
    const auto parent = connection.sessions();
    ASSERT_FALSE(parent);
    EXPECT_EQ(parent.error().code, TmuxErrorCode::io);
    connection.close();
    const auto closed = second->sessions();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
}

/** @brief Cancellation after complete mutation delivery preserves server effects while sibling
 * queries and successful mutations remain independent. */
TEST(NativeRequestScope, CompleteMutationCancellationPreservesEffectsAndSiblings) {
    Server server;
    native::OperationRegistry registry;
    ASSERT_TRUE(registry.add<CreateSession>());
    ASSERT_TRUE(registry.add<ListSessions>());
    ASSERT_TRUE(registry.add<RenameSession>());
    ASSERT_TRUE(registry.add<SendPaneInput>());
    auto catalog = std::move(registry).freeze();
    ASSERT_TRUE(catalog);
    const auto endpoint = std::filesystem::temp_directory_path() /
                          ("tmux-cxx-scope-" + std::to_string(static_cast<long long>(::getpid())));
    OwnedSocketPath socket_path{endpoint.string() + ".native"};
    posix::OwnedFd listener(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    ASSERT_GE(listener.get(), 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    ASSERT_LT(socket_path.value.size(), sizeof(address.sun_path));
    std::memcpy(address.sun_path, socket_path.value.c_str(), socket_path.value.size() + 1);
    ASSERT_EQ(::bind(listener.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)),
              0);
    ASSERT_EQ(::listen(listener.get(), 2), 0);
    NativeServerChannel channel(endpoint.string());
    channel.server_instance = server.server_instance();
    const auto handshake =
        native::decode_handshake(native::encode_handshake(catalog->descriptions()));
    ASSERT_TRUE(handshake);
    channel.negotiated_handshake = *handshake;
    std::promise<std::string> admission;
    auto admitted = admission.get_future();
    std::promise<std::string> peer_completion;
    auto peer_completed = peer_completion.get_future();
    /** @brief Apply the first mutation without replying, then serve independent sibling requests.
     */
    auto serve = [&] {
        auto first = accept_request(listener.get());
        if (!first) {
            admission.set_value(first.error().message);
            peer_completion.set_value(first.error().message);
            return;
        }
        const auto applied = native::invoke_request(first->frame, server, *catalog);
        if (!applied) {
            admission.set_value(applied.error().message);
            peer_completion.set_value(applied.error().message);
            return;
        }
        admission.set_value({});
        for (int count = 0; count < 3; ++count) {
            auto next = accept_request(listener.get());
            if (!next) {
                peer_completion.set_value(next.error().message);
                return;
            }
            const auto result = native::invoke_request(next->frame, server, *catalog);
            if (!result || !std::holds_alternative<native::Bytes>(*result) ||
                !send_reply(next->socket.get(), next->frame.operation, server,
                            std::get<native::Bytes>(*result))) {
                peer_completion.set_value("sibling request or reply failed");
                return;
            }
        }
        peer_completion.set_value({});
    };
    std::jthread peer(std::move(serve));
    NativeRequestScope cancelled;
    std::promise<Result<native::Bytes>> completion;
    auto completed = completion.get_future();
    /** @brief Submit one scoped mutation whose peer deliberately withholds its completion reply. */
    auto submit = [&] {
        native::NativePayloadWriter arguments;
        arguments.string("possibly-applied");
        arguments.string("/bin/cat");
        completion.set_value(channel.invoke_operation(CreateSession::description,
                                                      std::move(arguments), {}, 0, &cancelled));
    };
    std::jthread requester(std::move(submit));
    const auto admission_error = admitted.get();
    cancelled.cancel();
    EXPECT_TRUE(admission_error.empty()) << admission_error;
    const auto result = completed.get();
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, TmuxErrorCode::cancelled);
    EXPECT_EQ(cancelled.effects(), NativeRequestEffects::possible);
    NativeRequestScope query_scope;
    const auto sibling =
        channel.invoke_operation(ListSessions::description, {}, {}, 0, &query_scope);
    ASSERT_TRUE(sibling);
    EXPECT_EQ(query_scope.effects(), NativeRequestEffects::none);
    native::NativePayloadReader observed(*sibling);
    ASSERT_EQ(observed.u32(), 1U);
    const auto session = observed.session();
    EXPECT_EQ(session.name, "possibly-applied");
    NativeRequestScope successful;
    native::NativePayloadWriter rename;
    rename.u64(session.id.value);
    rename.string("reported-success");
    EXPECT_TRUE(channel.invoke_operation(RenameSession::description, std::move(rename), {}, 0,
                                         &successful));
    EXPECT_EQ(successful.effects(), NativeRequestEffects::reported_success);
    NativeRequestScope program_input;
    native::NativePayloadWriter input;
    input.u64(session.pane.value);
    input.string("accepted input");
    EXPECT_TRUE(channel.invoke_operation(SendPaneInput::description, std::move(input), {}, 0,
                                         &program_input));
    EXPECT_EQ(program_input.effects(), NativeRequestEffects::reported_success);
    EXPECT_TRUE(peer_completed.get().empty());
    EXPECT_EQ(server.sessions().front().name, "reported-success");
}

/** @brief Reject overlapping cursor reads without waiting behind an admitted native receive. */
TEST(NativeRequestScope, OverlappingStreamReadsRejectWithoutBlocking) {
    Server server;
    native::OperationRegistry registry;
    ASSERT_TRUE(registry.add<ObserveSessions>());
    ASSERT_TRUE(registry.add<WaitSessionEvents>());
    auto catalog = std::move(registry).freeze();
    ASSERT_TRUE(catalog);
    const auto endpoint =
        std::filesystem::temp_directory_path() /
        ("tmux-cxx-stream-overlap-" + std::to_string(static_cast<long long>(::getpid())));
    OwnedSocketPath socket_path{endpoint.string() + ".native"};
    posix::OwnedFd listener(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
    ASSERT_GE(listener.get(), 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    ASSERT_LT(socket_path.value.size(), sizeof(address.sun_path));
    std::memcpy(address.sun_path, socket_path.value.c_str(), socket_path.value.size() + 1);
    ASSERT_EQ(::bind(listener.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)),
              0);
    ASSERT_EQ(::listen(listener.get(), 2), 0);
    std::promise<std::string> admission;
    auto admitted = admission.get_future();
    std::binary_semaphore release_peer(0);
    /** @brief Establish the baseline, then retain the complete wait frame until cancellation. */
    auto serve = [&] {
        for (int count = 0; count < 2; ++count) {
            auto request = accept_request(listener.get());
            if (!request) {
                admission.set_value(request.error().message);
                return;
            }
            const auto reply = native::invoke_request(request->frame, server, *catalog);
            if (!reply || !std::holds_alternative<native::Bytes>(*reply) ||
                !send_reply(request->socket.get(), request->frame.operation, server,
                            std::get<native::Bytes>(*reply))) {
                admission.set_value("fixture baseline failed");
                return;
            }
        }
        auto wait = accept_request(listener.get());
        if (!wait || wait->frame.operation != WaitSessionEvents::description.id) {
            admission.set_value("fixture did not receive a complete wait request");
            return;
        }
        native::NativePayloadReader arguments(wait->frame.payload);
        if (arguments.string() != server.server_instance()) {
            admission.set_value("fixture wait owner differs");
            return;
        }
        (void)WaitSessionEvents::read(arguments);
        arguments.require_end();
        admission.set_value({});
        release_peer.acquire();
    };
    std::jthread peer(std::move(serve));
    ServerConnection connection(endpoint.string());
    auto subscribed = connection.subscribe_sessions();
    if (!subscribed) {
        release_peer.release();
        FAIL() << subscribed.error().message;
    }
    auto &stream = *subscribed;
    auto first_scope = std::make_shared<NativeRequestScope>();
    std::promise<Result<std::optional<SessionEventStreamItem>>> first_result;
    auto first_completed = first_result.get_future();
    /** @brief Keep the first stream read active behind the complete-frame peer barrier. */
    auto first_read = [&] { first_result.set_value(stream.next(750, first_scope)); };
    std::jthread first(std::move(first_read));
    const auto admission_error = admitted.get();
    if (!admission_error.empty()) {
        first_scope->cancel();
        release_peer.release();
        FAIL() << admission_error;
    }
    std::promise<Result<std::optional<SessionEventStreamItem>>> overlap_result;
    auto overlap_completed = overlap_result.get_future();
    /** @brief Attempt an independent read while the first request still owns the cursor. */
    auto overlap_read = [&] { overlap_result.set_value(stream.next()); };
    std::jthread overlap(std::move(overlap_read));
    const auto immediate = overlap_completed.wait_for(std::chrono::milliseconds(100));
    first_scope->cancel();
    stream.close();
    release_peer.release();
    EXPECT_EQ(immediate, std::future_status::ready);
    const auto rejected = overlap_completed.get();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    const auto cancelled = first_completed.get();
    ASSERT_FALSE(cancelled);
    EXPECT_EQ(cancelled.error().code, TmuxErrorCode::cancelled);
    EXPECT_EQ(first_scope->effects(), NativeRequestEffects::none);
}
} // namespace tmux_cxx
