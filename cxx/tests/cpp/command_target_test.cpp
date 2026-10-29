#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"
#include "pane/operations/select_pane_command.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "window_link/operations/next_window_command.hpp"
#include "window_link/operations/select_window_command.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <string>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Attach one identified control client without allocating a terminal fixture. */
Result<ClientId> attached_control_client(Server &server, SessionId session) {
    const auto client = StockClientLifecycle::accept(server);
    if (!client)
        return std::unexpected(client.error());
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::legacy_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::control);
    const auto identified =
        StockClientLifecycle::identify_command(server, *client, std::move(compatibility));
    if (!identified)
        return std::unexpected(identified.error());
    const auto attached = server.attach_client(*client, session);
    if (!attached)
        return std::unexpected(attached.error());
    return *client;
}
} // namespace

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

/** @brief Successful stock selection changes suffix defaults, including the exact session
 * membership. */
TEST(CommandTarget, SelectionUpdatesQueuedDefaults) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto source = server.create_session("selection-source", "/bin/cat");
    const auto other = server.create_session("selection-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(shared && split);
    ASSERT_TRUE(server.select_pane(source->pane));
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    const commands::CommandContext context{
        *client, commands::CommandTarget{source->id, source->link, source->window, source->pane}};
    const std::array selections{std::pair{"select-pane -t %" + std::to_string(split->id.value),
                                          "$" + std::to_string(source->id.value) + ":0:%" +
                                              std::to_string(split->id.value) + "\n"},
                                std::pair{std::string{"select-window -t selection-other:7"},
                                          "$" + std::to_string(other->id.value) + ":7:%" +
                                              std::to_string(split->id.value) + "\n"}};
    for (const auto &[selection, expected] : selections) {
        const auto list = commands::CommandList::from_control_text(
            catalogs->stock_commands,
            selection + "; display-message -p '#{session_id}:#{window_index}:#{pane_id}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
        const auto selected = queue.advance_one(server);
        ASSERT_TRUE(selected && selected->outcome);
        EXPECT_FALSE(selected->list_finished);
        const auto displayed = queue.advance_one(server);
        ASSERT_TRUE(displayed && displayed->outcome);
        EXPECT_EQ(displayed->outcome->output, expected);
        EXPECT_TRUE(queue.empty());
    }
    EXPECT_EQ(server.window(source->window)->pane, split->id);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, shared->id);
}

/** @brief Reusing a definition copies each admission's target independently of the caller's later
 * changes. */
TEST(CommandTarget, AdmissionsRetainIndependentDefaults) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto first = server.create_session("admission-first", "/bin/cat");
    const auto second = server.create_session("admission-second", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto list = commands::CommandList::from_control_text(
        catalogs->stock_commands, "display-message -p '#{session_id}:#{pane_id}'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    commands::CommandContext context{
        std::nullopt, commands::CommandTarget{first->id, first->link, first->window, first->pane}};
    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    context.current =
        commands::CommandTarget{second->id, second->link, second->window, second->pane};
    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    context.current.reset();
    for (const auto &session : {*first, *second}) {
        const auto displayed = queue.advance_one(server);
        ASSERT_TRUE(displayed && displayed->outcome);
        EXPECT_EQ(displayed->outcome->output, "$" + std::to_string(session.id.value) + ":%" +
                                                  std::to_string(session.pane.value) + "\n");
    }
    EXPECT_TRUE(queue.empty());
}

/** @brief Successful splitting makes the new pane the default for later commands in the same
 * admission. */
TEST(CommandTarget, SplitUpdatesQueuedDefault) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("split-current", "/bin/cat");
    ASSERT_TRUE(session);
    const auto list = commands::CommandList::from_control_text(
        catalogs->stock_commands, "split-window -t %" + std::to_string(session->pane.value) +
                                      " /bin/cat; display-message -p '#{pane_id}'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(
        queue.enqueue(*list,
                      {std::nullopt, commands::CommandTarget{session->id, session->link,
                                                             session->window, session->pane}},
                      commands::CommandSource::submitted));
    const auto split = queue.advance_one(server);
    ASSERT_TRUE(split && split->outcome);
    const auto window = server.window(session->window);
    ASSERT_TRUE(window);
    ASSERT_NE(window->pane, session->pane);
    const auto displayed = queue.advance_one(server);
    ASSERT_TRUE(displayed && displayed->outcome);
    EXPECT_EQ(displayed->outcome->output, "%" + std::to_string(window->pane.value) + "\n");
}

/** @brief Window navigation and selected creation propagate their resulting memberships into suffix
 * defaults. */
TEST(CommandTarget, WindowNavigationAndCreationUpdateQueuedDefaults) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto first = server.create_session("window-current", "/bin/cat");
    ASSERT_TRUE(first);
    const auto second = server.create_window(first->id, 4, "second", "/bin/cat");
    ASSERT_TRUE(second);
    for (const std::string command :
         {"next-window -t window-current", "previous-window -t window-current", "next-window",
          "previous-window", "select-window -t :4", "select-window -t :=4",
          "new-window -t window-current:7 -n created /bin/cat"}) {
        ASSERT_TRUE(server.select_window(first->link));
        const auto list = commands::CommandList::from_control_text(
            catalogs->stock_commands,
            command + "; display-message -p '#{window_index}:#{pane_id}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(
            queue.enqueue(*list,
                          {std::nullopt, commands::CommandTarget{first->id, first->link,
                                                                 first->window, first->pane}},
                          commands::CommandSource::submitted));
        const auto selected = queue.advance_one(server);
        ASSERT_TRUE(selected && selected->outcome);
        const auto current = server.sessions().front();
        const auto links = server.window_links(first->id);
        ASSERT_TRUE(links);
        const auto membership = std::ranges::find(*links, current.link, &WindowLinkSnapshot::id);
        ASSERT_NE(membership, links->end());
        const auto displayed = queue.advance_one(server);
        ASSERT_TRUE(displayed && displayed->outcome);
        EXPECT_EQ(displayed->outcome->output, std::to_string(membership->index) + ":%" +
                                                  std::to_string(current.pane.value) + "\n");
    }
}

/** @brief Already selected entities and detached creation preserve an admission's independent
 * current target. */
TEST(CommandTarget, NoopSelectionAndDetachedCreationPreserveDefaults) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto source = server.create_session("unchanged-source", "/bin/cat");
    const auto other = server.create_session("unchanged-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(split);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    for (const auto &command :
         std::array{"select-pane -t %" + std::to_string(split->id.value),
                    std::string{"select-window -t unchanged-other:0"},
                    std::string{"new-window -d -t unchanged-other:8 -n detached /bin/cat"},
                    std::string{"new-session -d -s detached-current /bin/cat"}}) {
        const auto list = commands::CommandList::from_control_text(
            catalogs->stock_commands, command + "; display-message -p '#{session_id}:#{pane_id}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list,
                                  {*client, commands::CommandTarget{source->id, source->link,
                                                                    source->window, source->pane}},
                                  commands::CommandSource::submitted));
        const auto selected = queue.advance_one(server);
        ASSERT_TRUE(selected && selected->outcome);
        const auto displayed = queue.advance_one(server);
        ASSERT_TRUE(displayed && displayed->outcome);
        EXPECT_EQ(displayed->outcome->output, "$" + std::to_string(source->id.value) + ":%" +
                                                  std::to_string(source->pane.value) + "\n");
    }
}

/** @brief Successful attachment replaces the old command target with the attached session's
 * selected membership. */
TEST(CommandTarget, AttachmentUpdatesQueuedDefault) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto source = server.create_session("attach-source", "/bin/cat");
    const auto other = server.create_session("attach-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    const auto list = commands::CommandList::from_control_text(
        catalogs->stock_commands,
        "attach-session -t attach-other; display-message -p '#{session_id}:#{pane_id}'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(
        *list,
        {*client, commands::CommandTarget{source->id, source->link, source->window, source->pane}},
        commands::CommandSource::submitted));
    const auto attached = queue.advance_one(server);
    ASSERT_TRUE(attached && attached->outcome);
    const auto displayed = queue.advance_one(server);
    ASSERT_TRUE(displayed && displayed->outcome);
    EXPECT_EQ(displayed->outcome->output, "$" + std::to_string(other->id.value) + ":%" +
                                              std::to_string(other->pane.value) + "\n");
}

/** @brief Stock navigation rejects a session's sole membership without changing entity or command
 * selection. */
TEST(CommandTarget, LoneMembershipNavigationPreservesDefaultsOnError) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto first = server.create_session("lone-current", "/bin/cat");
    const auto other = server.create_session("other-current", "/bin/cat");
    ASSERT_TRUE(first && other);
    commands::CommandContext context{
        std::nullopt, commands::CommandTarget{other->id, other->link, other->window, other->pane}};
    commands::CommandInvocation invocation{server, context};
    for (const std::string command : {"next-window", "previous-window"}) {
        const std::array arguments{command, std::string{"-t"}, std::string{"lone-current"}};
        const auto rejected = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::not_found);
        ASSERT_TRUE(context.current);
        EXPECT_EQ(context.current->window_link, other->link);
        EXPECT_EQ(server.sessions().front().revision, first->revision);
    }
}

/** @brief Pane mutations preserve success for ambiguous links without fabricating membership from
 * command defaults. */
TEST(CommandTarget, PaneMembershipUsesAttachmentAndDeclaresAmbiguity) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto source = server.create_session("pane-source", "/bin/cat");
    const auto other = server.create_session("pane-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto duplicate = server.link_window(source->window, other->id, 8);
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(shared && duplicate && split);
    ASSERT_TRUE(server.select_pane(source->pane));
    commands::CommandContext context{
        std::nullopt, commands::CommandTarget{other->id, shared->id, source->window, source->pane}};
    commands::CommandInvocation invocation{server, context};
    const std::array select_split{std::string{"select-pane"}, std::string{"-t"},
                                  "%" + std::to_string(split->id.value)};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, select_split));
    EXPECT_FALSE(context.current);
    EXPECT_EQ(server.window(source->window)->pane, split->id);
    ASSERT_TRUE(server.select_window(duplicate->id));
    const auto client = attached_control_client(server, other->id);
    ASSERT_TRUE(client);
    context.client = *client;
    const std::array select_original{std::string{"select-pane"}, std::string{"-t"},
                                     "%" + std::to_string(source->pane.value)};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, select_original));
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, other->id);
    EXPECT_EQ(context.current->window_link, duplicate->id);
    EXPECT_EQ(context.current->pane, source->pane);
}

/** @brief Omitted pane targets preserve the queued membership and inactive pane across selection
 * and splitting. */
TEST(CommandTarget, OmittedPaneTargetsPreserveQueuedMembership) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto list = commands::CommandList::from_control_text(
        catalogs->stock_commands,
        "select-pane; split-window -h /bin/cat; "
        "display-message -p '#{session_name}:#{window_index}:#{pane_id}'");
    ASSERT_TRUE(list) << list.error().message;
    Server server;
    const auto source = server.create_session("pane-source", "/bin/cat");
    const auto other = server.create_session("pane-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto active =
        server.split_pane(source->pane, PaneSplitOrientation::top_bottom, "/bin/cat");
    ASSERT_TRUE(shared && active);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(
        *list,
        {*client, commands::CommandTarget{other->id, shared->id, source->window, source->pane}},
        commands::CommandSource::submitted));
    const auto selected = queue.advance_one(server);
    ASSERT_TRUE(selected && selected->outcome);
    EXPECT_EQ(server.window(source->window)->pane, source->pane);
    const auto split = queue.advance_one(server);
    ASSERT_TRUE(split && split->outcome);
    const auto panes = server.panes(source->window);
    ASSERT_TRUE(panes && panes->size() == 3);
    EXPECT_EQ((*panes)[0].id, source->pane);
    EXPECT_EQ((*panes)[2].id, active->id);
    EXPECT_TRUE((*panes)[1].active);
    const auto displayed = queue.advance_one(server);
    ASSERT_TRUE(displayed && displayed->outcome);
    EXPECT_EQ(displayed->outcome->output,
              "pane-other:7:%" + std::to_string((*panes)[1].id.value) + "\n");
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
    EXPECT_TRUE(queue.empty());
}

/** @brief Reusable omitted-target definitions resolve stale memberships and changed attachments
 * only when executed. */
TEST(CommandTarget, OmittedPaneTargetsRevalidateBeforeEffects) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto list = commands::CommandList::from_control_text(
        catalogs->stock_commands,
        "split-window -h /bin/cat; display-message -p '#{session_name}:#{window_index}'");
    ASSERT_TRUE(list) << list.error().message;
    Server server;
    const auto source = server.create_session("pane-fallback", "/bin/cat");
    const auto other = server.create_session("pane-recent", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(shared);
    const auto client = attached_control_client(server, other->id);
    ASSERT_TRUE(client);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(
        *list,
        {*client, commands::CommandTarget{other->id, shared->id, source->window, source->pane}},
        commands::CommandSource::submitted));
    ASSERT_TRUE(server.unlink_window(shared->id));
    ASSERT_TRUE(server.attach_client(*client, source->id));
    const auto first = queue.advance_one(server);
    ASSERT_TRUE(first && first->outcome);
    EXPECT_EQ(server.panes(source->window)->size(), 2U);
    EXPECT_EQ(server.panes(other->window)->size(), 1U);
    const auto attached = queue.advance_one(server);
    ASSERT_TRUE(attached && attached->outcome);
    EXPECT_EQ(attached->outcome->output, "pane-fallback:0\n");

    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(server.attach_client(*client, other->id));
    const auto second = queue.advance_one(server);
    ASSERT_TRUE(second && second->outcome);
    EXPECT_EQ(server.panes(source->window)->size(), 2U);
    EXPECT_EQ(server.panes(other->window)->size(), 2U);
    const auto recent = queue.advance_one(server);
    ASSERT_TRUE(recent && recent->outcome);
    EXPECT_EQ(recent->outcome->output, "pane-recent:0\n");
}

/** @brief Missing sessions and stale invoking clients reject omitted targets without creating
 * panes. */
TEST(CommandTarget, OmittedPaneTargetsRejectMissingOwners) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    commands::CommandContext context;
    commands::CommandInvocation invocation{server, context};
    const std::array split{std::string{"split-window"}, std::string{"/bin/cat"}};
    const auto empty = catalogs->stock_commands.invoke(invocation, split);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, TmuxErrorCode::not_found);
    const auto session = server.create_session("pane-owner", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    context.client = *client;
    context.current =
        commands::CommandTarget{session->id, session->link, session->window, session->pane};
    StockClientLifecycle::disconnect(server, *client);
    const auto stale = catalogs->stock_commands.invoke(invocation, split);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
}

/** @brief Relative selection follows live logical pane order while preserving exact membership,
 * reusable definitions, and no-op defaults. */
TEST(CommandTarget, RelativeOffsetsPreserveWindowMembership) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto next = commands::CommandList::from_control_text(
        catalog, "select-pane -Z -t :.+; "
                 "display-message -p '#{session_name}:#{window_index}:#{pane_index}'");
    ASSERT_TRUE(next);
    const auto source = server.create_session("offset-source", "/bin/cat");
    const auto other = server.create_session("offset-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto last = server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto middle =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto duplicate = server.link_window(source->window, other->id, 8);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(last && middle && shared && duplicate && client);
    ASSERT_TRUE(server.select_window(duplicate->id));
    const commands::CommandContext retained{
        *client, commands::CommandTarget{other->id, shared->id, source->window, source->pane}};
    /** @brief Pair each changed active pane with its next logical pane and retained membership. */
    struct Case {
        PaneId active;           ///< Actual shared selection at execution.
        PaneId selected;         ///< Expected next pane in logical order.
        std::string_view output; ///< Exact membership and pane index observed by the suffix.
    };
    const std::array cases{Case{last->id, source->pane, "offset-other:7:0\n"},
                           Case{middle->id, last->id, "offset-other:7:2\n"}};
    for (const auto &sample : cases) {
        ASSERT_TRUE(server.select_pane(sample.active));
        ASSERT_TRUE(server.toggle_pane_zoom(sample.active));
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*next, retained, commands::CommandSource::submitted));
        const auto selected = queue.advance_one(server, &catalog);
        ASSERT_TRUE(selected && selected->outcome);
        EXPECT_EQ(server.window(source->window)->pane, sample.selected);
        EXPECT_EQ(server.window_zoom(source->window)->pane, sample.selected);
        const auto displayed = queue.advance_one(server, &catalog);
        ASSERT_TRUE(displayed && displayed->outcome);
        EXPECT_EQ(displayed->outcome->output, sample.output);
        EXPECT_TRUE(queue.empty());
    }
    const auto before = server.window(source->window)->revision;
    auto context = retained;
    commands::CommandInvocation invocation{server, context};
    const std::vector<std::string> unchanged{"select-pane", "-t", ":.-3"};
    ASSERT_TRUE(catalog.invoke(invocation, unchanged));
    EXPECT_EQ(server.window(source->window)->revision, before);
    EXPECT_EQ(server.window_zoom(source->window)->pane, last->id);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->pane, source->pane);
    EXPECT_EQ(context.current->window_link, shared->id);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, duplicate->id);
}

/** @brief Relative copy and resize actions retain caller context; relative splitting publishes its
 * newly created pane in the same membership. */
TEST(CommandTarget, RelativeOffsetsReachSharedPaneOperations) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto source = server.create_session("offset-actions", "/bin/cat");
    const auto other = server.create_session("offset-membership", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto last = server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto middle =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(last && middle && shared);
    ASSERT_TRUE(server.select_pane(source->pane));
    commands::CommandContext context{
        std::nullopt, commands::CommandTarget{other->id, shared->id, source->window, middle->id}};
    commands::CommandInvocation invocation{server, context};
    const std::vector<std::string> copy{"copy-mode", "-t", ":.-"};
    ASSERT_TRUE(catalog.invoke(invocation, copy));
    ASSERT_TRUE(server.copy_mode(last->id)->mode);
    EXPECT_FALSE(server.copy_mode(middle->id)->mode);
    EXPECT_FALSE(server.copy_mode(source->pane)->mode);
    const std::vector<std::string> begin{"send-keys", "-X", "-t", ":.-", "begin-selection"};
    ASSERT_TRUE(catalog.invoke(invocation, begin));
    EXPECT_TRUE(server.copy_mode(last->id)->mode->selection);
    const std::vector<std::string> resize{"resize-pane", "-t", ":.-", "-x", "25"};
    ASSERT_TRUE(catalog.invoke(invocation, resize));
    EXPECT_EQ(server.panes(source->window)->back().columns, 25U);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->pane, middle->id);
    EXPECT_EQ(context.current->window_link, shared->id);
    EXPECT_EQ(server.window(source->window)->pane, source->pane);
    const std::vector<std::string> zoom{"resize-pane", "-Z", "-t", ":.-"};
    ASSERT_TRUE(catalog.invoke(invocation, zoom));
    EXPECT_EQ(server.window_zoom(source->window)->pane, last->id);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->pane, middle->id);
    const std::vector<std::string> split{"split-window", "-h", "-t", ":.+", "/bin/cat"};
    ASSERT_TRUE(catalog.invoke(invocation, split));
    const auto panes = server.panes(source->window);
    ASSERT_TRUE(panes && panes->size() == 4);
    EXPECT_EQ((*panes)[0].id, source->pane);
    EXPECT_EQ((*panes)[2].id, middle->id);
    EXPECT_EQ((*panes)[3].id, last->id);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->pane, (*panes)[1].id);
    EXPECT_EQ(context.current->window_link, shared->id);
}

/** @brief Bounded signed offsets wrap in logical order; malformed offsets reject before pane
 * effects. */
TEST(CommandTarget, RelativeOffsetsValidateBeforeEffects) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto session = server.create_session("offset-bounds", "/bin/cat");
    ASSERT_TRUE(session);
    const auto last =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto middle =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(last && middle);
    commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{session->id, session->link, session->window, session->pane}};
    commands::CommandInvocation invocation{server, context};
    const std::array<std::pair<const char *, PaneId>, 6> cases{{{":.+4", middle->id},
                                                                {":.-4", last->id},
                                                                {":.+2147483647", middle->id},
                                                                {":.-2147483647", last->id},
                                                                {":.+3", session->pane},
                                                                {":.-3", session->pane}}};
    for (const auto &[text, expected] : cases) {
        ASSERT_TRUE(server.select_pane(session->pane));
        const std::vector<std::string> select{"select-pane", "-t", text};
        ASSERT_TRUE(catalog.invoke(invocation, select));
        EXPECT_EQ(server.window(session->window)->pane, expected);
    }
    const auto before = server.window(session->window)->revision;
    for (const auto *text : {":.+0", ":.-0", ":.+2147483648", ":.-2147483648", ":.+x", ":.--1",
                             ":.++1", ":.+1x", ":.", ":0.+"}) {
        const std::vector<std::string> select{"select-pane", "-t", text};
        const auto invalid = catalog.invoke(invocation, select);
        ASSERT_FALSE(invalid) << text;
        EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
        EXPECT_EQ(server.window(session->window)->revision, before);
    }
}

/** @brief Layout fallback follows live attachment and session activity without repairing stale or
 * absent caller defaults. */
TEST(CommandTarget, OmittedLayoutsPreserveFallbackContext) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto source = server.create_session("layout-fallback-source", "/bin/cat");
    const auto other = server.create_session("layout-fallback-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    ASSERT_TRUE(server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.split_pane(other->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto client = attached_control_client(server, other->id);
    ASSERT_TRUE(shared && client);
    commands::CommandContext context{
        *client, commands::CommandTarget{other->id, shared->id, source->window, source->pane}};
    commands::CommandInvocation invocation{server, context};
    ASSERT_TRUE(server.unlink_window(shared->id));
    const auto source_before = server.window(source->window)->revision;
    const std::vector<std::string> select{"select-layout", "even-vertical"};
    ASSERT_TRUE(catalog.invoke(invocation, select));
    EXPECT_EQ(server.window(source->window)->revision, source_before);
    EXPECT_EQ(server.panes(other->window)->front().columns, 80U);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, other->id);
    EXPECT_EQ(context.current->window_link, shared->id);
    EXPECT_EQ(context.current->window, source->window);
    EXPECT_EQ(context.current->pane, source->pane);

    ASSERT_TRUE(server.attach_client(*client, source->id));
    context.client.reset();
    context.current.reset();
    ASSERT_TRUE(catalog.invoke(invocation, select));
    EXPECT_EQ(server.panes(source->window)->front().columns, 80U);
    EXPECT_FALSE(context.current);
}

/** @brief Missing owners and disconnected invokers reject pane and window adjustments before
 * geometry or zoom effects. */
TEST(CommandTarget, AdjustmentsRejectMissingOwners) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    commands::CommandContext context;
    commands::CommandInvocation invocation{server, context};
    for (const std::vector<std::string> &arguments : {std::vector<std::string>{"resize-pane", "-Z"},
                                                      {"select-layout", "-n"},
                                                      {"next-layout"},
                                                      {"previous-layout"}}) {
        const auto absent = catalog.invoke(invocation, arguments);
        ASSERT_FALSE(absent);
        EXPECT_EQ(absent.error().code, TmuxErrorCode::not_found);
    }
    const auto session = server.create_session("adjustment-owner", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    const auto client = attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    context.client = *client;
    context.current =
        commands::CommandTarget{session->id, session->link, session->window, session->pane};
    StockClientLifecycle::disconnect(server, *client);
    const auto before = server.window(session->window)->revision;
    const auto pane = "%" + std::to_string(session->pane.value);
    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"resize-pane", "-R", "-t", pane},
          {"resize-pane", "-x", "25", "-t", pane},
          {"resize-pane", "-Z"},
          {"next-layout", "-t", "adjustment-owner:0"},
          {"previous-layout", "-t", "adjustment-owner:0"},
          {"select-layout", "-t", "adjustment-owner:0", "even-vertical"},
          {"select-layout", "-n"},
          {"select-pane", "-t", ":.+"},
          {"split-window", "-t", ":.+", "/bin/cat"},
          {"copy-mode", "-t", ":.-"},
          {"send-keys", "-X", "-t", ":.+", "begin-selection"},
          {"resize-pane", "-Z", "-t", ":.-"}}) {
        const auto stale = catalog.invoke(invocation, arguments);
        ASSERT_FALSE(stale);
        EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
        EXPECT_EQ(server.window(session->window)->revision, before);
        EXPECT_FALSE(server.window_zoom(session->window)->pane);
    }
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
