#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "server/api_catalogs.hpp"
#include "support/control_client.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <string>

namespace tmux_cxx {
using test::attached_control_client;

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

/** @brief Exact pane targets choose session activity and current-or-lowest membership independently
 * of caller defaults and attachment. */
TEST(CommandTarget, PaneMembershipUsesSessionActivity) {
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
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->session, other->id);
    EXPECT_EQ(context.current->window_link, shared->id);
    EXPECT_EQ(context.current->pane, split->id);
    EXPECT_EQ(server.window(source->window)->pane, split->id);
    const auto client = attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    context.client = *client;
    ASSERT_TRUE(attached_control_client(server, other->id));
    ASSERT_TRUE(server.select_window(duplicate->id));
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

} // namespace tmux_cxx
