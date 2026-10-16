#include "hook/hook_limits.hpp"
#include "hook/hook_native_codec.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>

namespace tmux_cxx {
namespace native = protocol::native;
namespace {
/** @brief Decode one complete hook snapshot and reject unconsumed native bytes. */
HookTableSnapshot decode_hook_snapshot(const native::Bytes &bytes) {
    native::NativePayloadReader reader(bytes);
    auto snapshot = native::read_hook_table_snapshot(reader);
    reader.require_end();
    return snapshot;
}
/** @brief Encode a session-owned hook selection for native assignment requests. */
native::NativePayloadWriter session_hook_request(SessionId session) {
    native::NativePayloadWriter request;
    request.u16(2);
    request.u64(session.value);
    request.string("session-renamed");
    return request;
}
} // namespace

/** @brief Registered hook operations mutate the same owner table exposed by in-process inspection.
 */
TEST(HookNative, RegisteredAssignmentsShareServerState) {
    Server server;
    const auto session = server.create_session("hooks", "/bin/cat");
    ASSERT_TRUE(session);
    const auto &catalog = ServerApiCatalogs::borrow(server).native_operations;
    auto request = session_hook_request(session->id);
    request.u16(1);
    request.string("setb -b assigned 'two words'");
    auto assigned = catalog.invoke(native::OperationId{63}, server, request.bytes);
    ASSERT_TRUE(assigned) << assigned.error().message;

    request = session_hook_request(session->id);
    request.string("");
    auto appended = catalog.invoke(native::OperationId{64}, server, request.bytes);
    ASSERT_TRUE(appended);
    ASSERT_TRUE(std::holds_alternative<native::Bytes>(*appended));
    native::NativePayloadReader index(std::get<native::Bytes>(*appended));
    EXPECT_EQ(index.u32(), 1U);
    EXPECT_TRUE(index.finished());

    request = session_hook_request(session->id);
    request.u32(7);
    request.string("set-buffer -b assigned changed");
    ASSERT_TRUE(catalog.invoke(native::OperationId{65}, server, request.bytes));
    const auto snapshot = server.hooks(SessionHooks{session->id});
    ASSERT_TRUE(snapshot);
    const auto &hook = snapshot->hooks.at(2);
    ASSERT_EQ(hook.name, "session-renamed");
    ASSERT_TRUE(hook.members);
    ASSERT_EQ(hook.members->size(), 3U);
    EXPECT_EQ(hook.members->at(0).commands.at(0).name, "set-buffer");
    EXPECT_EQ(hook.members->at(0).commands.at(0).arguments.back(), "two words");
    EXPECT_TRUE(hook.members->at(1).commands.empty());
    EXPECT_EQ(hook.members->at(2).index, 7U);

    request = session_hook_request(session->id);
    request.u32(7);
    auto removed = catalog.invoke(native::OperationId{66}, server, request.bytes);
    ASSERT_TRUE(removed);
    native::NativePayloadReader removed_value(std::get<native::Bytes>(*removed));
    EXPECT_EQ(removed_value.u16(), 1U);
    request = session_hook_request(session->id);
    ASSERT_TRUE(catalog.invoke(native::OperationId{67}, server, request.bytes));
    const auto cleared = server.hooks(SessionHooks{session->id});
    ASSERT_TRUE(cleared);
    EXPECT_FALSE(cleared->hooks.at(2).members);

    native::NativePayloadWriter owner;
    owner.u16(2);
    owner.u64(session->id.value);
    auto inspected = catalog.invoke(native::OperationId{68}, server, owner.bytes);
    ASSERT_TRUE(inspected);
    native::NativePayloadReader reply(std::get<native::Bytes>(*inspected));
    EXPECT_EQ(reply.string(), server.server_instance());
    EXPECT_EQ(reply.u16(), 2U);
    EXPECT_EQ(reply.u64(), session->id.value);
}

/** @brief Invalid owner tags, presence flags, and trailing traffic cannot replace an assignment. */
TEST(HookNative, RejectsMalformedAssignmentBeforeEffects) {
    Server server;
    const auto session = server.create_session("hooks", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "session-renamed", ""));
    const auto original = server.hooks(SessionHooks{session->id});
    ASSERT_TRUE(original);
    const auto &catalog = ServerApiCatalogs::borrow(server).native_operations;
    auto request = session_hook_request(session->id);
    request.u16(0);
    ASSERT_TRUE(catalog.invoke(native::OperationId{63}, server, request.bytes));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "session-renamed", ""));
    for (const auto failure : {0, 1, 2}) {
        request = session_hook_request(session->id);
        request.u16(failure == 1 ? 2 : 0);
        if (failure == 0)
            request.bytes[0] = 5;
        if (failure == 2)
            request.u16(0);
        auto rejected = catalog.invoke(native::OperationId{63}, server, request.bytes);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::protocol);
        const auto unchanged = server.hooks(SessionHooks{session->id});
        ASSERT_TRUE(unchanged);
        EXPECT_EQ(*unchanged, *original);
    }
}
/** @brief Hook inspection retains arbitrary argument bytes and all three local-assignment states.
 */
TEST(HookNative, SnapshotBytesAndMalformedDefinitions) {
    const HookTableSnapshot original{
        "server",
        SessionHooks{SessionId{1}},
        {{"session-created", HookScope::session, std::nullopt},
         {"session-closed", HookScope::session, std::vector<HookMemberSnapshot>{}},
         {"session-renamed", HookScope::session,
          std::vector<HookMemberSnapshot>{{0, {}},
                                          {7, {{"set-buffer", {"", std::string{"\xff\0", 2}}}}}}}}};
    native::NativePayloadWriter writer;
    native::write_hook_table_snapshot(writer, original);
    EXPECT_EQ(decode_hook_snapshot(writer.bytes), original);
    for (std::size_t length = 0; length < writer.bytes.size(); ++length) {
        native::Bytes truncated(writer.bytes.begin(),
                                writer.bytes.begin() + static_cast<std::ptrdiff_t>(length));
        EXPECT_THROW(decode_hook_snapshot(truncated), std::invalid_argument);
    }
    writer.u16(0);
    EXPECT_THROW(decode_hook_snapshot(writer.bytes), std::invalid_argument);
    for (const auto failure : {0, 1, 2, 3, 4, 5, 6}) {
        auto malformed = original;
        switch (failure) {
        case 0:
            malformed.owner = SessionHooks{SessionId{0}};
            break;
        case 1:
            malformed.hooks[0].scope = HookScope::pane;
            break;
        case 2:
            malformed.hooks[1].name = malformed.hooks[0].name;
            break;
        case 3:
            malformed.hooks[2].members.value().at(1).index = 0;
            break;
        case 4:
            malformed.hooks[2].members.value().at(1).commands[0].arguments.assign(1000, "");
            break;
        case 5:
            malformed.hooks[2].members.value().at(1).commands[0].arguments = {
                std::string(hook_table_byte_limit, 'x')};
            break;
        case 6:
            malformed.hooks[2].members.value().resize(hook_table_member_limit + 1);
            break;
        }
        writer.bytes.clear();
        native::write_hook_table_snapshot(writer, malformed);
        EXPECT_THROW(decode_hook_snapshot(writer.bytes), std::invalid_argument) << failure;
    }
    writer.bytes.clear();
    writer.string("server");
    native::write_hook_owner(writer, SessionHooks{SessionId{1}});
    writer.u32(std::numeric_limits<std::uint32_t>::max());
    EXPECT_THROW(decode_hook_snapshot(writer.bytes), std::invalid_argument);
}

/** @brief Catalog publication enforces the declaration bound used by native inspection. */
TEST(HookNative, ExcessDeclarationsFailBeforePublication) {
    std::vector<std::string> names;
    names.reserve(hook_catalog_name_limit + 1);
    std::vector<HookDescription> descriptions;
    for (std::size_t index = 0; index <= hook_catalog_name_limit; ++index) {
        names.push_back("hook-" + std::to_string(index));
        descriptions.push_back({names.back(), HookScope::session});
    }
    EXPECT_FALSE(HookCatalog::from_definitions({descriptions}));
}
} // namespace tmux_cxx
