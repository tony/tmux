#include "client/stock_client_lifecycle.hpp"
#include "platform/posix/owned_fd.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_activity.hpp"
#include "support/pane_output.hpp"
#include "window/window_size.hpp"

#include <tmux_cxx/window/operations/create_window.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <pty.h>
#include <sys/ioctl.h>

namespace tmux_cxx {
namespace {
/** @brief Give a session an ordinary client with borrowed terminal routes duplicated for ownership.
 */
Result<ClientId> attach_terminal(Server &server, SessionId session, int terminal) {
    auto client = StockClientLifecycle::accept(server);
    if (!client)
        return std::unexpected(client.error());
    auto identified = StockClientLifecycle::identify_terminal(
        server, *client, posix::OwnedFd(::dup(terminal)), posix::OwnedFd(::dup(terminal)),
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::modern_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::command));
    if (!identified)
        return std::unexpected(identified.error());
    auto attached = server.attach_client(*client, session);
    if (!attached)
        return std::unexpected(attached.error());
    return client;
}
} // namespace

/** @brief Omitted window arguments use free indices while detached creation preserves queued
 * targets. */
TEST(WindowDefaults, FreeIndexAndDetachedCreationPreserveMembershipContext) {
    Server server;
    const auto session = server.create_session("window-default", "/bin/cat");
    const auto other = server.create_session("window-other", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    const auto second = server.create_window(session->id, 2, "second", "/bin/cat");
    ASSERT_TRUE(second);
    const auto second_window = server.window(second->window);
    ASSERT_TRUE(second_window);
    ASSERT_TRUE(server.select_window(second->id));
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{session->id, second->id, second->window, second_window->pane}};
    commands::CommandInvocation invocation(server, context);
    const std::array<std::string, 1> arguments{"new-window"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, arguments));
    ASSERT_TRUE(context.current);
    const auto links = server.window_links(session->id);
    ASSERT_TRUE(links);
    ASSERT_EQ(links->size(), 3U);
    EXPECT_EQ((*links)[1].index, 1U);
    EXPECT_EQ(server.window((*links)[1].window)->name, "sh");
    EXPECT_EQ(context.current->window_link, (*links)[1].id);
    EXPECT_EQ(server.session_window_selection(session->id)->current_link, (*links)[1].id);
    const auto current = *context.current;
    const std::array<std::string, 4> detached{"neww", "-d", "-t", "window-other"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, detached));
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, current.session);
    EXPECT_EQ(context.current->window_link, current.window_link);
    EXPECT_EQ(context.current->window, current.window);
    EXPECT_EQ(context.current->pane, current.pane);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
    EXPECT_EQ(server.window_links(other->id)->size(), 2U);
    EXPECT_EQ(server.window(second->window)->pane, second_window->pane);
}

/** @brief Default creation honors valid queued context before attachment and activity fallback. */
TEST(WindowDefaults, QueuedClientAndActivityTargetsRemainDistinctFromAttachmentPreference) {
    Server server;
    const auto older = server.create_session("older-unattached", "/bin/cat");
    const auto recent = server.create_session("recent-attached", "/bin/cat");
    ASSERT_TRUE(older);
    ASSERT_TRUE(recent);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    ASSERT_TRUE(StockClientLifecycle::identify_command(
        server, *client,
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::modern_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::control)));
    ASSERT_TRUE(server.attach_client(*client, recent->id));
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandContext context{
        *client, commands::CommandTarget{older->id, older->link, older->window, older->pane}};
    commands::CommandInvocation invocation(server, context);
    const std::array<std::string, 2> arguments{"new-window", "-d"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, arguments));
    EXPECT_EQ(server.window_links(older->id)->size(), 2U);
    EXPECT_EQ(server.window_links(recent->id)->size(), 1U);
    context.current->pane = recent->pane;
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, arguments));
    EXPECT_EQ(server.window_links(recent->id)->size(), 2U);
    EXPECT_EQ(server.window_links(older->id)->size(), 2U);
    context.current.reset();
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, arguments));
    EXPECT_EQ(server.window_links(recent->id)->size(), 3U);
    context.client.reset();
    SessionActivity::record(server, recent->id);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, arguments));
    EXPECT_EQ(server.window_links(recent->id)->size(), 4U);
    EXPECT_EQ(server.window_links(older->id)->size(), 2U);
    context.client = ClientId{999};
    const auto stale = catalogs->stock_commands.invoke(invocation, arguments);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.window_links(recent->id)->size(), 4U);
}

/** @brief Selection commands reject malformed targets and resolve invalid defaults through the live
 * client or session activity. */
TEST(WindowDefaults, SelectionCommandsRevalidateDefaults) {
    for (const auto &arguments :
         std::vector<std::vector<std::string>>{{"next-window"},
                                               {"previous-window"},
                                               {"select-window", "-t", ":7"},
                                               {"select-window", "-t", ":=7"}}) {
        Server server;
        const auto older = server.create_session("older-selection", "/bin/cat");
        const auto recent = server.create_session("recent-selection", "/bin/cat");
        ASSERT_TRUE(older && recent);
        const auto older_link = server.create_window(older->id, 7, "older", "/bin/cat");
        const auto recent_link = server.create_window(recent->id, 7, "recent", "/bin/cat");
        ASSERT_TRUE(older_link && recent_link);
        const auto client = StockClientLifecycle::accept(server);
        ASSERT_TRUE(client);
        ASSERT_TRUE(StockClientLifecycle::identify_command(
            server, *client,
            protocol::tmux::TmuxCompatibilityPolicy{}.assess(
                protocol::tmux::modern_profile,
                protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
                protocol::tmux::ConnectionMode::control)));
        ASSERT_TRUE(server.attach_client(*client, recent->id));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        commands::CommandContext context{
            *client, commands::CommandTarget{older->id, older->link, older->window, recent->pane}};
        commands::CommandInvocation invocation(server, context);
        ASSERT_TRUE(catalog.invoke(invocation, arguments));
        EXPECT_EQ(server.session_window_selection(recent->id)->current_link, recent_link->id);
        EXPECT_EQ(server.session_window_selection(older->id)->current_link, older->link);
        context.current.reset();
        context.client = ClientId{999};
        const auto missing_client = catalog.invoke(invocation, arguments);
        ASSERT_FALSE(missing_client);
        EXPECT_EQ(missing_client.error().code, TmuxErrorCode::not_found);
        context.client.reset();
        SessionActivity::record(server, older->id);
        ASSERT_TRUE(catalog.invoke(invocation, arguments));
        EXPECT_EQ(server.session_window_selection(older->id)->current_link, older_link->id);
        const auto revision = server.sessions().front().revision;
        for (const std::string target : {":", ":=", ":-1", ":=7suffix", ":2147483648"}) {
            const std::array invalid{std::string{"select-window"}, std::string{"-t"}, target};
            const auto rejected = catalog.invoke(invocation, invalid);
            ASSERT_FALSE(rejected);
            EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
            EXPECT_EQ(server.sessions().front().revision, revision);
        }
    }
}

/** @brief A linked window's other session cannot choose a new program's initial dimensions. */
TEST(WindowDefaults, InitialGeometryUsesDestinationClientBeforeSpawn) {
    Server server;
    const auto destination = server.create_session("sized-destination", "/bin/cat");
    const auto other = server.create_session("sized-other", "/bin/cat");
    ASSERT_TRUE(destination);
    ASSERT_TRUE(other);
    int master = -1, slave = -1, other_master = -1, other_slave = -1;
    winsize destination_size{8, 60, 0, 0}, other_size{12, 70, 0, 0};
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, &destination_size), 0);
    posix::OwnedFd master_owner(master), slave_owner(slave);
    ASSERT_TRUE(attach_terminal(server, destination->id, slave));
    ASSERT_EQ(::openpty(&other_master, &other_slave, nullptr, nullptr, &other_size), 0);
    posix::OwnedFd other_master_owner(other_master), other_slave_owner(other_slave);
    ASSERT_TRUE(attach_terminal(server, other->id, other_slave));
    const auto shared = server.link_window(destination->window, other->id, 7);
    ASSERT_TRUE(shared);
    ASSERT_TRUE(server.select_window(shared->id));
    ASSERT_EQ(server.window(destination->window)->rows, 12U);
    destination_size = winsize{9, 61, 0, 0};
    ASSERT_EQ(::ioctl(slave, TIOCSWINSZ, &destination_size), 0);
    const auto created =
        server.create_window(destination->id, 1, "initial-size", "stty size; exec /bin/cat");
    ASSERT_TRUE(created);
    EXPECT_TRUE(test::await_pane_output(server, server.window(created->window)->pane, "9 61\r\n"));
    EXPECT_EQ(server.window(created->window)->rows, 9U);
    EXPECT_EQ(server.window(created->window)->columns, 61U);
    EXPECT_EQ(server.session_window_selection(destination->id)->current_link, destination->link);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, shared->id);
    EXPECT_EQ(server.window(destination->window)->rows, 12U);
}

/** @brief A detached session's retained viewport does not replace the default new-window size. */
TEST(WindowDefaults, NoOrdinaryClientUsesDefaultInitialGeometry) {
    Server server;
    const auto session = server.create_session("no-sizing-client", "/bin/cat", {9, 61});
    ASSERT_TRUE(session);
    const auto created =
        server.create_window(session->id, 1, "default-size", "stty size; exec /bin/cat");
    ASSERT_TRUE(created);
    EXPECT_TRUE(test::await_pane_output(server, server.window(created->window)->pane, "24 80\r\n"));
    EXPECT_EQ(server.window(created->window)->rows, 24U);
    EXPECT_EQ(server.window(created->window)->columns, 80U);
}

/** @brief One captured offer sizes creation and selection despite later external terminal changes.
 */
TEST(WindowDefaults, CapturedGeometryAndInvalidOffersHaveDefinedEffects) {
    Server server;
    const auto session = server.create_session("captured-size", "/bin/cat");
    ASSERT_TRUE(session);
    int master = -1, slave = -1;
    winsize size{8, 60, 0, 0};
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, &size), 0);
    posix::OwnedFd master_owner(master), slave_owner(slave);
    const auto client = attach_terminal(server, session->id, slave);
    ASSERT_TRUE(client);
    const auto captured = LatestClientWindowSize::initial_size(server, session->id, *client);
    ASSERT_TRUE(captured);
    size = winsize{12, 70, 0, 0};
    ASSERT_EQ(::ioctl(slave, TIOCSWINSZ, &size), 0);
    const auto created = CreateWindow::execute(
        server, {session->id, std::nullopt, "captured", "stty size; exec /bin/cat", *captured});
    ASSERT_TRUE(created);
    EXPECT_TRUE(test::await_pane_output(server, server.window(created->window)->pane, "8 60\r\n"));
    ASSERT_TRUE(SelectWindow::execute(server, {created->id, *captured}));
    EXPECT_EQ(server.window(created->window)->rows, 8U);
    EXPECT_EQ(server.window(created->window)->columns, 60U);
    const auto before = server.window_links(session->id);
    ASSERT_TRUE(before);
    const auto invalid = CreateWindow::execute(
        server, {session->id, std::nullopt, "invalid", "/bin/cat", terminal::CellSize{0, 60}});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
    const auto stale = LatestClientWindowSize::initial_size(server, session->id, ClientId{999});
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    size = winsize{512, 512, 0, 0};
    ASSERT_EQ(::ioctl(slave, TIOCSWINSZ, &size), 0);
    const auto oversized = LatestClientWindowSize::initial_size(server, session->id, *client);
    ASSERT_FALSE(oversized);
    EXPECT_EQ(oversized.error().code, TmuxErrorCode::unsupported);
    EXPECT_EQ(server.window_links(session->id)->size(), before->size());
    EXPECT_EQ(server.session_window_selection(session->id)->current_link, created->id);
    EXPECT_EQ(server.pane_pty_descriptors().size(), 2U);
}
} // namespace tmux_cxx
