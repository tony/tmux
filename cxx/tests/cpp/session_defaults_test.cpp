#include "client/client_key_input.hpp"
#include "client/operations/attach_session_command.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/create_session_command.hpp"
#include "session/session_selection.hpp"
#include "support/descriptor_limit_guard.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <pty.h>
#include <sys/ioctl.h>

namespace tmux_cxx {
namespace {
/** @brief Prepare stock new-session syntax and execute it in an explicitly supplied context. */
Result<commands::CommandOutcome> run_new(Server &server, commands::CommandContext &context,
                                         std::span<const std::string> arguments) {
    auto request = CreateSessionCommand::read(arguments);
    if (!request)
        return std::unexpected(request.error());
    commands::CommandInvocation invocation(server, context);
    return CreateSessionCommand::execute(invocation, std::move(*request));
}

/** @brief Give an accepted client the existing terminal-free control attachment route. */
Result<void> identify_control(Server &server, ClientId client) {
    return StockClientLifecycle::identify_command(
        server, client,
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::modern_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::control));
}

/** @brief Execute omitted-target attachment against the current client and server state. */
Result<commands::CommandOutcome> attach_default(Server &server, commands::CommandContext &context) {
    auto request = AttachSessionCommand::read({});
    if (!request)
        return std::unexpected(request.error());
    commands::CommandInvocation invocation(server, context);
    return AttachSessionCommand::execute(invocation, std::move(*request));
}

/** @brief Drain owned pane readiness until its program reports the expected initial dimensions. */
bool await_initial_size(Server &server, PaneId pane, std::string_view expected) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(750);
    const auto descriptors = server.pane_pty_descriptors();
    const auto descriptor = std::ranges::find(descriptors, pane, &std::pair<PaneId, int>::first);
    if (descriptor == descriptors.end())
        return false;
    while (Clock::now() < deadline) {
        server.advance_pane_pty_io(pane);
        const auto output = server.read_pane_output(pane);
        if (output && output->find(expected) != output->npos)
            return true;
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        pollfd ready{descriptor->second, POLLIN, 0};
        if (::poll(&ready, 1, static_cast<int>(std::max<std::int64_t>(0, remaining))) <= 0)
            return false;
    }
    return false;
}
} // namespace

/** @brief Programs receive validated initial dimensions before their first instruction executes. */
TEST(SessionDefaults, InitialProgramGeometryPrecedesSpawn) {
    Server server;
    const auto invalid = server.create_session("invalid-size", "/bin/cat", {0, 60});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(server.sessions().empty());
    EXPECT_TRUE(server.pane_pty_descriptors().empty());
    const auto created = server.create_session("initial-size", "stty size; exec /bin/cat", {8, 60});
    ASSERT_TRUE(created);
    EXPECT_TRUE(await_initial_size(server, created->pane, "8 60\r\n"));
    const auto text = server.read_pane_text(created->pane);
    ASSERT_TRUE(text);
    EXPECT_EQ(text->rows, 8);
    EXPECT_EQ(text->columns, 60);
}

/** @brief Attached creation measures current terminal dimensions before starting the program. */
TEST(SessionDefaults, AttachedCreationStartsAtInvokingTerminalGeometry) {
    int master = -1;
    int slave = -1;
    winsize initial{8, 60, 0, 0};
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, &initial), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    Server server;
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    ASSERT_TRUE(StockClientLifecycle::identify_terminal(
        server, *client, posix::OwnedFd(::dup(slave_owner.get())),
        posix::OwnedFd(::dup(slave_owner.get())),
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::legacy_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::command)));
    winsize current{9, 61, 0, 0};
    ASSERT_EQ(::ioctl(slave_owner.get(), TIOCSWINSZ, &current), 0);
    commands::CommandContext context{*client};
    const std::array<std::string, 3> arguments{"-s", "terminal-size", "stty size; exec /bin/cat"};
    ASSERT_TRUE(run_new(server, context, arguments));
    ASSERT_TRUE(context.current);
    EXPECT_TRUE(await_initial_size(server, context.current->pane, "9 61\r\n"));
    const auto text = server.read_pane_text(context.current->pane);
    ASSERT_TRUE(text);
    EXPECT_EQ(text->rows, 9);
    EXPECT_EQ(text->columns, 61);
}

/** @brief Native empty names stay invalid while stock numeric allocation never reuses ordinals. */
TEST(SessionDefaults, NumericNamesConsumeNamedCollisionsDeletionAndSpawnFailure) {
    Server server;
    protocol::native::NativePayloadWriter native_request;
    native_request.string("");
    native_request.string("/bin/cat");
    protocol::native::NativePayloadReader native_reader(native_request.bytes);
    EXPECT_FALSE(CreateSession::execute(server, CreateSession::read(native_reader)));
    EXPECT_TRUE(native_reader.finished());
    commands::CommandContext context;
    const std::array<std::string, 2> unnamed{"-d", "/bin/cat"};
    ASSERT_TRUE(run_new(server, context, unnamed));
    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().name, "0");
    EXPECT_EQ(server.sessions().front().id, SessionId{1});
    const auto first = server.sessions().front().id;
    ASSERT_TRUE(server.create_session("2", "/bin/cat"));
    ASSERT_TRUE(run_new(server, context, unnamed));
    EXPECT_EQ(server.sessions().back().name, "3");
    EXPECT_EQ(server.sessions().back().id, SessionId{4});
    ASSERT_TRUE(server.kill_session(first));
    ASSERT_TRUE(run_new(server, context, unnamed));
    EXPECT_EQ(server.sessions().back().name, "4");
    {
        test::DescriptorLimitGuard limit;
        ASSERT_TRUE(limit.block_allocation());
        EXPECT_FALSE(server.create_session("failed", "/bin/cat"));
    }
    ASSERT_TRUE(run_new(server, context, unnamed));
    EXPECT_EQ(server.sessions().back().name, "6");
    EXPECT_EQ(server.sessions().back().id, SessionId{7});
}

/** @brief Attached creation rejects missing identification and terminal routes before a session. */
TEST(SessionDefaults, AttachedCreationRequiresUsableInvokingRoute) {
    Server server;
    commands::CommandContext context;
    const std::array<std::string, 3> arguments{"-s", "attached", "/bin/cat"};
    ASSERT_TRUE(CreateSessionCommand::read(arguments));
    EXPECT_FALSE(run_new(server, context, arguments));
    const auto command_client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(command_client);
    context.client = *command_client;
    EXPECT_FALSE(run_new(server, context, arguments));
    ASSERT_TRUE(StockClientLifecycle::identify_command(
        server, *command_client,
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::modern_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::command)));
    EXPECT_FALSE(run_new(server, context, arguments));
    EXPECT_TRUE(server.sessions().empty());
    EXPECT_TRUE(server.pane_pty_descriptors().empty());

    const auto control_client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(control_client);
    ASSERT_TRUE(identify_control(server, *control_client));
    context.client = *control_client;
    const auto created = run_new(server, context, arguments);
    ASSERT_TRUE(created);
    EXPECT_EQ(created->continuation, commands::ClientContinuation::attached);
    ASSERT_EQ(server.sessions().size(), 1U);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, server.sessions().front().id);
}

/** @brief Default attachment prefers the invoking selection, then unattached and recent sessions.
 */
TEST(SessionDefaults, AttachmentDefaultsResolveAtExecution) {
    Server server;
    const auto first = server.create_session("a", "/bin/cat");
    const auto second = server.create_session("z", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto older_client = StockClientLifecycle::accept(server);
    const auto newer_client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(older_client && newer_client);
    ASSERT_TRUE(identify_control(server, *older_client));
    ASSERT_TRUE(identify_control(server, *newer_client));
    ASSERT_TRUE(server.attach_client(*older_client, second->id));
    commands::CommandContext context{*newer_client};
    ASSERT_TRUE(attach_default(server, context));
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, first->id);
    ASSERT_TRUE(server.attach_client(*older_client, second->id));
    ASSERT_TRUE(attach_default(server, context));
    EXPECT_EQ(context.current->session, first->id);
    ASSERT_TRUE(server.attach_client(*older_client, second->id));
    ASSERT_TRUE(server.detach_client(*older_client));
    ASSERT_TRUE(server.detach_client(*newer_client));
    context.current.reset();
    ASSERT_TRUE(attach_default(server, context));
    EXPECT_EQ(context.current->session, second->id);
}

/** @brief Failed creation restores a newly activated terminal and does not leave a session. */
TEST(SessionDefaults, FailedAttachedCreationRestoresTerminal) {
    Server server;
    const auto existing = server.create_session("duplicate", "/bin/cat");
    ASSERT_TRUE(existing);
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    termios original{};
    ASSERT_EQ(::tcgetattr(slave_owner.get(), &original), 0);
    const auto original_flags = ::fcntl(slave_owner.get(), F_GETFL);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    ASSERT_TRUE(StockClientLifecycle::identify_terminal(
        server, *client, posix::OwnedFd(::dup(slave_owner.get())),
        posix::OwnedFd(::dup(slave_owner.get())),
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::legacy_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::command)));
    commands::CommandContext context{*client};
    const std::array<std::string, 3> arguments{"-s", "duplicate", "/bin/cat"};
    ASSERT_TRUE(CreateSessionCommand::read(arguments));
    EXPECT_FALSE(run_new(server, context, arguments));
    ASSERT_EQ(server.sessions().size(), 1U);
    termios restored{};
    ASSERT_EQ(::tcgetattr(slave_owner.get(), &restored), 0);
    EXPECT_EQ(restored.c_lflag, original.c_lflag);
    EXPECT_EQ(restored.c_iflag, original.c_iflag);
    EXPECT_EQ(restored.c_oflag, original.c_oflag);
    EXPECT_EQ(::fcntl(slave_owner.get(), F_GETFL), original_flags);

    master_owner.reset();
    const std::array<std::string, 3> lost_terminal{"-s", "lost-terminal", "/bin/cat"};
    EXPECT_FALSE(run_new(server, context, lost_terminal));
    EXPECT_EQ(server.sessions().size(), 1U);
}

/** @brief Accepted key input and terminal resumption update activity independently of revisions. */
TEST(SessionDefaults, InputAndResumeChangeDefaultActivity) {
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    Server server;
    const auto first = server.create_session("input", "/bin/cat");
    const auto second = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto terminal = StockClientLifecycle::accept(server);
    const auto control = StockClientLifecycle::accept(server);
    ASSERT_TRUE(terminal && control);
    ASSERT_TRUE(StockClientLifecycle::identify_terminal(
        server, *terminal, posix::OwnedFd(::dup(slave_owner.get())),
        posix::OwnedFd(::dup(slave_owner.get())),
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::legacy_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::interactive)));
    ASSERT_TRUE(identify_control(server, *control));
    ASSERT_TRUE(server.attach_client(*terminal, first->id));
    ASSERT_TRUE(server.attach_client(*control, second->id));
    EXPECT_EQ(SessionSelection::default_target(server), second->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto prefix = server.session_prefix_keys(first->id);
    ASSERT_TRUE(prefix);
    ClientKeyInput input;
    ASSERT_TRUE(input.append("x"));
    input.begin_routing_turn();
    ASSERT_TRUE(input.route_pending(server, *terminal,
                                    {first->id, first->link, first->window, first->pane}, *prefix,
                                    16, catalogs->key_tables));
    EXPECT_EQ(SessionSelection::default_target(server), first->id);
    ASSERT_TRUE(server.attach_client(*control, second->id));
    EXPECT_EQ(SessionSelection::default_target(server), second->id);
    ASSERT_TRUE(StockClientLifecycle::resume(server, *terminal));
    EXPECT_EQ(SessionSelection::default_target(server), first->id);
    ASSERT_TRUE(server.rename_session(second->id, "renamed"));
    EXPECT_EQ(SessionSelection::default_target(server), first->id);
}
} // namespace tmux_cxx
