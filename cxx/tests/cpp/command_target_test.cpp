#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"
#include "pane/operations/select_pane_command.hpp"
#include "protocol/native/operation_registry.hpp"
#include "support/control_client.hpp"
#include "window_link/operations/next_window_command.hpp"
#include "window_link/operations/select_window_command.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>

namespace tmux_cxx {
using test::attached_control_client;

/** @brief Capture the most recently active session when neither queued defaults nor attachment
 * select one. */
TEST(CommandTarget, CapturesRecentSessionFallback) {
    Server server;
    const auto earlier = server.create_session("zeta", "/bin/cat");
    const auto later = server.create_session("alpha", "/bin/cat");
    ASSERT_TRUE(earlier && later);
    const auto second = server.create_window(earlier->id, 1, "second", "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.select_window(second->id));
    const auto client = attached_control_client(server, earlier->id);
    ASSERT_TRUE(client);
    commands::CommandContext context;
    commands::CommandInvocation invocation{server, context};
    const auto targets = commands::capture_format_targets(invocation);
    ASSERT_TRUE(targets);
    const auto recent = commands::resolve_format_session(*targets, std::nullopt);
    ASSERT_TRUE(recent);
    EXPECT_EQ((*recent)->values.session.id, earlier->id);
    const auto other = server.create_window(later->id, 1, "other", "/bin/cat");
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.select_window(other->id));
    ASSERT_TRUE(server.attach_client(*client, later->id));
    const auto retained = commands::resolve_format_target(*targets, std::nullopt);
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->context.session->session.id, earlier->id);
    EXPECT_EQ(retained->context.window_link->link.id, second->id);
    EXPECT_FALSE(context.current);
    const auto refreshed = commands::capture_format_targets(invocation);
    ASSERT_TRUE(refreshed);
    const auto current = commands::resolve_format_session(*refreshed, std::nullopt);
    ASSERT_TRUE(current);
    EXPECT_EQ((*current)->values.session.id, later->id);
}

/** @brief Current command targets select exact memberships and inactive panes without changing
 * observed entity selections. */
TEST(CommandTarget, CurrentPreservesMembershipAndPaneSelectionFacts) {
    Server server;
    const auto source = server.create_session("target-source", "/bin/cat");
    const auto other = server.create_session("target-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(shared && split);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    commands::CommandContext context{
        *client, commands::CommandTarget{other->id, shared->id, source->window, source->pane}};
    commands::CommandInvocation invocation{server, context};
    const auto targets = commands::capture_format_targets(invocation);
    ASSERT_TRUE(targets);
    const auto session = commands::resolve_format_session(*targets, std::nullopt);
    ASSERT_TRUE(session);
    EXPECT_EQ((*session)->values.session.id, other->id);
    const auto target = commands::resolve_format_target(*targets, std::nullopt);
    ASSERT_TRUE(target);
    const auto format = commands::TmuxFormat::compile(
        "#{session_id}:#{window_index}:#{pane_id}:#{window_active}:#{pane_active}");
    ASSERT_TRUE(format);
    const auto rendered = format->expand(target->context);
    ASSERT_TRUE(rendered);
    EXPECT_EQ(*rendered, "$" + std::to_string(other->id.value) + ":7:%" +
                             std::to_string(source->pane.value) + ":0:0");
    const auto explicit_source = commands::resolve_format_target(*targets, "target-source:0");
    ASSERT_TRUE(explicit_source);
    EXPECT_EQ(explicit_source->context.session->session.id, source->id);
    EXPECT_EQ(explicit_source->context.pane->pane.id, split->id);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
    EXPECT_EQ(server.window(source->window)->pane, split->id);
}

/** @brief Invalid default relationships fall back to attachment, including unlinked memberships
 * whose shared window remains alive. */
TEST(CommandTarget, InvalidCurrentUsesLiveAttachmentFallback) {
    Server server;
    const auto source = server.create_session("fallback-source", "/bin/cat");
    const auto other = server.create_session("fallback-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(shared);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    const commands::CommandTarget current{other->id, shared->id, source->window, source->pane};
    commands::CommandContext context{*client, current};
    commands::CommandInvocation invocation{server, context};
    const auto valid_targets = commands::capture_format_targets(invocation);
    ASSERT_TRUE(valid_targets);
    const auto valid = commands::resolve_format_target(*valid_targets, std::nullopt);
    ASSERT_TRUE(valid);
    EXPECT_EQ(valid->context.window_link->link.id, shared->id);
    const std::array mismatched{
        commands::CommandTarget{source->id, shared->id, source->window, source->pane},
        commands::CommandTarget{other->id, source->link, source->window, source->pane},
        commands::CommandTarget{other->id, shared->id, other->window, other->pane},
        commands::CommandTarget{other->id, shared->id, source->window, other->pane}};
    for (const auto &candidate : mismatched) {
        context.current = candidate;
        const auto targets = commands::capture_format_targets(invocation);
        ASSERT_TRUE(targets);
        const auto fallback = commands::resolve_format_target(*targets, std::nullopt);
        ASSERT_TRUE(fallback);
        EXPECT_EQ(fallback->context.window_link->link.id, source->link);
        EXPECT_EQ(fallback->context.pane->pane.id, source->pane);
    }
    context.current = current;
    ASSERT_TRUE(server.unlink_window(shared->id));
    ASSERT_TRUE(server.window(source->window));
    const auto targets = commands::capture_format_targets(invocation);
    ASSERT_TRUE(targets);
    const auto fallback = commands::resolve_format_target(*targets, std::nullopt);
    ASSERT_TRUE(fallback);
    EXPECT_EQ(fallback->context.window_link->link.id, source->link);
    const auto explicit_stale = commands::resolve_format_target(*targets, "fallback-other:7");
    ASSERT_FALSE(explicit_stale);
    EXPECT_EQ(explicit_stale.error().code, TmuxErrorCode::not_found);
}

/** @brief Clientless targeting permits sole-session defaults while explicit and stale client
 * identities retain their failures. */
TEST(CommandTarget, ClientAbsenceDiffersFromStaleIdentity) {
    Server server;
    const auto session = server.create_session("clientless-target", "/bin/cat");
    ASSERT_TRUE(session);
    commands::CommandContext context{};
    commands::CommandInvocation invocation{server, context};
    const auto targets = commands::capture_format_targets(invocation);
    ASSERT_TRUE(targets);
    const auto default_target = commands::resolve_format_target(*targets, std::nullopt);
    ASSERT_TRUE(default_target);
    EXPECT_EQ(default_target->context.session->session.id, session->id);
    const auto explicit_missing = commands::resolve_format_target(*targets, "missing-target:0");
    ASSERT_FALSE(explicit_missing);
    EXPECT_EQ(explicit_missing.error().code, TmuxErrorCode::not_found);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    context.client = *client;
    StockClientLifecycle::disconnect(server, *client);
    const auto stale_client = commands::capture_format_targets(invocation);
    ASSERT_FALSE(stale_client);
    EXPECT_EQ(stale_client.error().code, TmuxErrorCode::not_found);
}

/** @brief Startup rejects target-changing commands when their live client, selection, or membership
 * queries are absent. */
TEST(CommandTarget, LiveQueryDependenciesAreRequired) {
    protocol::native::OperationRegistry pane_operations;
    ASSERT_TRUE(pane_operations.add<SelectPane>());
    ASSERT_TRUE(pane_operations.add<ListSessions>());
    ASSERT_TRUE(pane_operations.add<ListWindowLinks>());
    ASSERT_TRUE(pane_operations.add<ListPanes>());
    const auto pane_native = std::move(pane_operations).freeze();
    ASSERT_TRUE(pane_native);
    commands::CommandRegistry pane_commands;
    ASSERT_TRUE(pane_commands.add<SelectPaneCommand>());
    EXPECT_FALSE(std::move(pane_commands).freeze(*pane_native));

    protocol::native::OperationRegistry window_operations;
    ASSERT_TRUE(window_operations.add<SelectWindow>());
    ASSERT_TRUE(window_operations.add<ListSessions>());
    ASSERT_TRUE(window_operations.add<ListWindowLinks>());
    const auto window_native = std::move(window_operations).freeze();
    ASSERT_TRUE(window_native);
    commands::CommandRegistry window_commands;
    ASSERT_TRUE(window_commands.add<SelectWindowCommand>());
    EXPECT_FALSE(std::move(window_commands).freeze(*window_native));

    protocol::native::OperationRegistry navigation_operations;
    ASSERT_TRUE(navigation_operations.add<NextWindow>());
    ASSERT_TRUE(navigation_operations.add<ListSessions>());
    const auto navigation_native = std::move(navigation_operations).freeze();
    ASSERT_TRUE(navigation_native);
    commands::CommandRegistry navigation_commands;
    ASSERT_TRUE(navigation_commands.add<NextWindowCommand>());
    EXPECT_FALSE(std::move(navigation_commands).freeze(*navigation_native));
}
} // namespace tmux_cxx
