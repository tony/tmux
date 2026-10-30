#include "hook/hook_diagnostic_codec.hpp"
#include "hook/hook_diagnostics.hpp"
#include "hook/hook_limits.hpp"
#include "hook/hook_native_codec.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>

namespace tmux_cxx {
namespace native = protocol::native;
namespace {
/** @brief Decode diagnostic traffic and reject an unconsumed suffix. */
HookDiagnosticsSnapshot decode_diagnostics(const native::Bytes &bytes) {
    native::NativePayloadReader reader(bytes);
    auto snapshot = native::read_hook_diagnostics_snapshot(reader);
    reader.require_end();
    return snapshot;
}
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

/** @brief Expose copied command facts through the registered query without draining failures. */
TEST(HookNative, DiagnosticsQueryCopiesCapturedCommandFacts) {
    Server server;
    static constexpr std::array flags{
        commands::CommandFlag{'v', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    const std::array<std::string, 7> input{"-vv", "-t",  "one", "-t", std::string{"\xff\0", 2},
                                           "--",  "tail"};
    auto parsed = commands::CommandArguments::parse({flags, 1, 1}, input);
    ASSERT_TRUE(parsed);
    HookInvocation invocation{
        {"after-rename-session", HookScope::session},
        CommandHookSubject{"rename-session",
                           std::make_shared<const commands::CommandArguments>(std::move(*parsed))},
        std::nullopt};
    HookDiagnostics::record(server, invocation,
                            {TmuxErrorCode::io, "retained\xff failure", "rename-session"});
    const auto &catalog = ServerApiCatalogs::borrow(server).native_operations;
    const auto response = catalog.invoke(native::OperationId{74}, server, {});
    ASSERT_TRUE(response);
    ASSERT_TRUE(std::holds_alternative<native::Bytes>(*response));
    auto snapshot = decode_diagnostics(std::get<native::Bytes>(*response));
    EXPECT_EQ(snapshot.server_instance, server.server_instance());
    ASSERT_EQ(snapshot.records.size(), 1U);
    EXPECT_EQ(snapshot.discarded, 0U);
    const auto &record = snapshot.records.front();
    EXPECT_EQ(record.error.operation, "rename-session");
    EXPECT_EQ(record.error.message, "retained\\xFF failure");
    const auto &command = std::get<CommandHookSnapshot>(record.subject);
    EXPECT_EQ(command.name, "rename-session");
    EXPECT_EQ(command.arguments, std::vector<std::string>{"tail"});
    ASSERT_EQ(command.flags.size(), 2U);
    EXPECT_EQ(command.flags[0].name, 't');
    EXPECT_EQ(command.flags[0].count, 2U);
    EXPECT_EQ(command.flags[0].values, (std::vector<std::string>{"one", std::string{"\xff\0", 2}}));
    EXPECT_EQ(command.flags[1].name, 'v');
    EXPECT_EQ(command.flags[1].count, 2U);
    EXPECT_TRUE(command.flags[1].values.empty());
    snapshot.records.clear();
    EXPECT_EQ(server.hook_diagnostics().records.size(), 1U);
    native::NativePayloadWriter trailing;
    trailing.u16(0);
    EXPECT_FALSE(catalog.invoke(native::OperationId{74}, server, trailing.bytes));
}

/** @brief Preserve all trigger alternatives while rejecting malformed or oversized diagnostics. */
TEST(HookNative, DiagnosticCodecValidatesOwnedFactsAndLimits) {
    constexpr auto large_identity = std::uint64_t{1} << 60;
    const HookDiagnosticsSnapshot original{
        "server",
        {{"session-renamed",
          HookScope::session,
          SessionHookSubject{SessionId{large_identity}, "captured"},
          HookTargetSnapshot{SessionId{1}, WindowLinkId{2}, WindowId{3}, PaneId{4}},
          {TmuxErrorCode::not_found, "missing", "rename-session", "server"}},
         {"window-renamed",
          HookScope::window,
          WindowHookSubject{WindowId{3}, "window"},
          std::nullopt,
          {TmuxErrorCode::io, "window error"}},
         {"pane-mode-changed",
          HookScope::pane,
          PaneHookSubject{PaneId{4}, {WindowId{3}, "pane window"}},
          std::nullopt,
          {TmuxErrorCode::closed, "pane error"}},
         {"after-rename-session",
          HookScope::session,
          CommandHookSnapshot{"rename-session", {{'t', 1, {std::string{"\xff\0", 2}}}}, {"name"}},
          std::nullopt,
          {TmuxErrorCode::backpressure, "command error"}},
         {"session-renamed",
          HookScope::session,
          ExplicitHookSubject{},
          std::nullopt,
          {TmuxErrorCode::unsupported, "explicit error"}}},
        std::numeric_limits<std::uint64_t>::max()};
    native::NativePayloadWriter writer;
    native::write_hook_diagnostics_snapshot(writer, original);
    const auto copied = decode_diagnostics(writer.bytes);
    ASSERT_EQ(copied.records.size(), 5U);
    EXPECT_EQ(copied.discarded, std::numeric_limits<std::uint64_t>::max());
    EXPECT_EQ(std::get<SessionHookSubject>(copied.records[0].subject).id.value, large_identity);
    ASSERT_TRUE(copied.records[0].target);
    EXPECT_EQ(copied.records[0].target->window_link, WindowLinkId{2});
    EXPECT_EQ(std::get<WindowHookSubject>(copied.records[1].subject).name, "window");
    EXPECT_EQ(std::get<PaneHookSubject>(copied.records[2].subject).window.name, "pane window");
    EXPECT_EQ(std::get<CommandHookSnapshot>(copied.records[3].subject).flags[0].values[0],
              (std::string{"\xff\0", 2}));
    EXPECT_TRUE(std::holds_alternative<ExplicitHookSubject>(copied.records[4].subject));
    native::NativePayloadReader before_scope(writer.bytes);
    (void)before_scope.string();
    (void)before_scope.u64();
    (void)before_scope.u32();
    (void)before_scope.string();
    const auto scope_offset = writer.bytes.size() - before_scope.remaining().size();
    for (const std::uint16_t scope : {3, 0x100, 0xffff}) {
        auto malformed = writer.bytes;
        native::NativePayloadWriter tag;
        tag.u16(scope);
        std::ranges::copy(tag.bytes, malformed.begin() + static_cast<std::ptrdiff_t>(scope_offset));
        EXPECT_THROW(decode_diagnostics(malformed), std::invalid_argument) << scope;
    }
    for (std::size_t size = 0; size < writer.bytes.size(); ++size) {
        native::Bytes truncated(writer.bytes.begin(),
                                writer.bytes.begin() + static_cast<std::ptrdiff_t>(size));
        EXPECT_THROW(decode_diagnostics(truncated), std::invalid_argument);
    }
    writer.u16(0);
    EXPECT_THROW(decode_diagnostics(writer.bytes), std::invalid_argument);
    for (const auto failure : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}) {
        auto malformed = original;
        switch (failure) {
        case 0:
            malformed.records.resize(hook_diagnostic_count_limit + 1, original.records[0]);
            break;
        case 1:
            malformed.records[0].error.message.assign(hook_diagnostic_byte_limit, 'x');
            break;
        case 2:
            malformed.records[0].error.code = TmuxErrorCode::none;
            break;
        case 3:
            malformed.records[0].error.server_instance = "other-server";
            break;
        case 4:
            malformed.records[0].target->pane = PaneId{0};
            break;
        case 5:
            malformed.records[0].scope = HookScope::window;
            break;
        case 6:
            std::get<SessionHookSubject>(malformed.records[0].subject).id = SessionId{0};
            break;
        case 7:
            std::get<CommandHookSnapshot>(malformed.records[3].subject).flags[0].count = 2;
            break;
        case 8:
            std::get<CommandHookSnapshot>(malformed.records[3].subject).flags[0].name = '?';
            break;
        case 9:
            std::get<CommandHookSnapshot>(malformed.records[3].subject).arguments.assign(1001, "");
            break;
        }
        writer.bytes.clear();
        native::write_hook_diagnostics_snapshot(writer, malformed);
        EXPECT_THROW(decode_diagnostics(writer.bytes), std::invalid_argument) << failure;
    }
    writer.bytes.clear();
    writer.string("server");
    writer.u64(0);
    writer.u32(std::numeric_limits<std::uint32_t>::max());
    EXPECT_THROW(decode_diagnostics(writer.bytes), std::invalid_argument);
}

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
