#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "server/api_catalogs.hpp"
#include "support/control_client.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tmux_cxx {
using test::attached_control_client;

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

} // namespace tmux_cxx
