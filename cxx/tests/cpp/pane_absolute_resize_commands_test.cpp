#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "pane/operations/resize_pane_command.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/pane/operations/resize_pane_to.hpp>
#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <variant>
#include <vector>

namespace tmux_cxx {
/** @brief Reused resize definitions adjust each queued inactive pane while retaining its exact
 * window membership. */
TEST(PaneAbsoluteResizeCommands, OmittedTargetsResolveForEachAdmission) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "resize-pane -R 3; resizep -x 25; resize-pane -Z; "
                 "display-message -p '#{session_name}:#{window_index}:#{pane_index}'");
    ASSERT_TRUE(list) << list.error().message;
    const auto source = server.create_session("resize-source", "/bin/cat");
    const auto other = server.create_session("resize-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto source_active =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto other_active =
        server.split_pane(other->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(source_active && other_active && shared);
    /** @brief Pair each admission's target with its active sibling and unchanged context output. */
    struct Case {
        commands::CommandTarget
            target;                ///< Exact membership and inactive pane retained by the queue.
        PaneId active;             ///< Sibling that remains active until the zoom command.
        std::string_view location; ///< Expected context after all adjustments.
    };
    const std::array cases{Case{{other->id, shared->id, source->window, source->pane},
                                source_active->id,
                                "resize-other:7:0\n"},
                           Case{{other->id, other->link, other->window, other->pane},
                                other_active->id,
                                "resize-other:0:0\n"}};
    for (const auto &sample : cases) {
        const auto before = server.panes(sample.target.window)->front().columns;
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, {std::nullopt, sample.target},
                                  commands::CommandSource::submitted));
        const auto relative = queue.advance_one(server, &catalog);
        ASSERT_TRUE(relative && relative->outcome);
        EXPECT_EQ(server.panes(sample.target.window)->front().columns, before + 3);
        EXPECT_EQ(server.window(sample.target.window)->pane, sample.active);
        const auto absolute = queue.advance_one(server, &catalog);
        ASSERT_TRUE(absolute && absolute->outcome);
        EXPECT_EQ(server.panes(sample.target.window)->front().columns, 25U);
        EXPECT_EQ(server.window(sample.target.window)->pane, sample.active);
        const auto zoom = queue.advance_one(server, &catalog);
        ASSERT_TRUE(zoom && zoom->outcome);
        EXPECT_EQ(server.window_zoom(sample.target.window)->pane, sample.target.pane);
        const auto context = queue.advance_one(server, &catalog);
        ASSERT_TRUE(context && context->outcome);
        EXPECT_EQ(context->outcome->output, sample.location);
        EXPECT_TRUE(queue.empty());
    }
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
}

/** @brief Absolute flags retain optional dimensions and accept only bounded positive cell counts.
 */
TEST(PaneAbsoluteResizeCommands, TypedRequestsPreserveDimensions) {
    const std::vector<std::string> both{"-y", "ignored", "-y", "8", "-t", "%7", "-x", "25"};
    const auto both_arguments =
        commands::CommandArguments::parse(*ResizePaneCommand::description.arguments, both);
    ASSERT_TRUE(both_arguments);
    const auto parsed = ResizePaneCommand::read(*both_arguments);
    ASSERT_TRUE(parsed);
    const auto *absolute = std::get_if<ResizePaneCommand::AbsoluteResize>(&parsed->adjustment);
    ASSERT_NE(absolute, nullptr);
    ASSERT_TRUE(parsed->target);
    EXPECT_EQ(std::get<PaneId>(*parsed->target), PaneId{7});
    EXPECT_EQ(absolute->columns, 25U);
    EXPECT_EQ(absolute->rows, 8U);

    const std::vector<std::string> columns{"-t", "%7", "-x", "2147483647"};
    const auto columns_arguments =
        commands::CommandArguments::parse(*ResizePaneCommand::description.arguments, columns);
    ASSERT_TRUE(columns_arguments);
    const auto maximum = ResizePaneCommand::read(*columns_arguments);
    ASSERT_TRUE(maximum);
    absolute = std::get_if<ResizePaneCommand::AbsoluteResize>(&maximum->adjustment);
    ASSERT_NE(absolute, nullptr);
    EXPECT_EQ(absolute->columns,
              static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()));
    EXPECT_FALSE(absolute->rows);

    const std::vector<std::string> rows{"-y", "1", "-t", "%7"};
    const auto rows_arguments =
        commands::CommandArguments::parse(*ResizePaneCommand::description.arguments, rows);
    ASSERT_TRUE(rows_arguments);
    const auto minimum = ResizePaneCommand::read(*rows_arguments);
    ASSERT_TRUE(minimum);
    absolute = std::get_if<ResizePaneCommand::AbsoluteResize>(&minimum->adjustment);
    ASSERT_NE(absolute, nullptr);
    EXPECT_FALSE(absolute->columns);
    EXPECT_EQ(absolute->rows, 1U);

    const std::vector<std::string> relative{"-R", "-t", "%7", "2"};
    const auto relative_arguments =
        commands::CommandArguments::parse(*ResizePaneCommand::description.arguments, relative);
    ASSERT_TRUE(relative_arguments);
    const auto movement = ResizePaneCommand::read(*relative_arguments);
    ASSERT_TRUE(movement);
    const auto *border = std::get_if<ResizePaneCommand::RelativeResize>(&movement->adjustment);
    ASSERT_NE(border, nullptr);
    ASSERT_TRUE(movement->target);
    EXPECT_EQ(std::get<PaneId>(*movement->target), PaneId{7});
    EXPECT_EQ(border->direction, PaneResizeDirection::right);
    EXPECT_EQ(border->cells, 2U);
}

/** @brief Absolute commands resize shared panes and reject ambiguous input without touching copy
 * state. */
TEST(PaneAbsoluteResizeCommands, SharedGeometryAndRejectedFormsPreserveOwnership) {
    Server server;
    const auto session = server.create_session("absolute-command", "/bin/cat");
    const auto other = server.create_session("absolute-linked", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::top_bottom, "/bin/cat"));
    ASSERT_TRUE(server.select_pane(session->pane));
    const auto shared = server.link_window(session->window, other->id, 7);
    ASSERT_TRUE(shared);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const std::string target = "%" + std::to_string(session->pane.value);

    const std::vector<std::string> both{"resizep", "-y", "8", "-t", target, "-x", "25"};
    const auto resized = catalogs->stock_commands.invoke(invocation, both);
    ASSERT_TRUE(resized) << (resized ? "" : resized.error().message);
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*resized);
    ASSERT_NE(outcome, nullptr);
    EXPECT_TRUE(outcome->output.empty());
    EXPECT_EQ(outcome->continuation, commands::ClientContinuation::unchanged);
    auto panes = server.panes(session->window);
    ASSERT_TRUE(panes);
    ASSERT_EQ(panes->size(), 3U);
    EXPECT_EQ(panes->front().id, session->pane);
    EXPECT_EQ(panes->front().columns, 25U);
    EXPECT_EQ(panes->front().rows, 8U);
    EXPECT_TRUE(panes->front().active);
    EXPECT_EQ(server.window_links(other->id)->back().id, shared->id);

    const std::vector<std::string> relative{"resize-pane", "-R", "-t", target, "2"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, relative));
    EXPECT_EQ(server.panes(session->window)->front().columns, 27U);
    const std::vector<std::string> columns{"resize-pane", "-t", target, "-x", "26"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, columns));
    EXPECT_EQ(server.panes(session->window)->front().columns, 26U);
    EXPECT_EQ(server.panes(session->window)->front().rows, 8U);
    const std::vector<std::string> rows{"resizep", "-y", "9", "-t", target};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, rows));
    EXPECT_EQ(server.panes(session->window)->front().columns, 26U);
    EXPECT_EQ(server.panes(session->window)->front().rows, 9U);

    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto before = server.window(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    const auto text_before = server.read_pane_text(session->pane);
    ASSERT_TRUE(before);
    ASSERT_TRUE(copy_before);
    ASSERT_TRUE(copy_before->mode);
    ASSERT_TRUE(copy_before->mode->selection);
    ASSERT_TRUE(text_before);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, rows));
    EXPECT_EQ(server.window(session->window)->revision, before->revision);
    EXPECT_EQ(server.copy_mode(session->pane)->display_revision, copy_before->display_revision);

    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"resize-pane"},
          {"resize-pane", "-t", target},
          {"resize-pane", "-x", "25", "-t"},
          {"resize-pane", "-t", target, "-x"},
          {"resize-pane", "-t", target, "-x", ""},
          {"resize-pane", "-t", target, "-x", "0"},
          {"resize-pane", "-t", target, "-y", "0"},
          {"resize-pane", "-t", target, "-x", "-1"},
          {"resize-pane", "-t", target, "-y", "2147483648"},
          {"resize-pane", "-t", target, "-x", "4294967296"},
          {"resize-pane", "-t", target, "-x", "50%"},
          {"resize-pane", "-t", target, "-y", "25%"},
          {"resize-pane", "-t", target, "-x", "25", "-y", "0"},
          {"resize-pane", "-t", target, "-x", "25", "-R"},
          {"resize-pane", "-U", "-t", target, "-y", "8"},
          {"resize-pane", "-t", target, "-x", "25", "2"},
          {"resize-pane", "-t", target, "-x", "25", "-Z"},
          {"resize-pane", "-t", target, "-y", "8", "-T"},
          {"resize-pane", "-t", "%0", "-x", "25"},
          {"resize-pane", "-t", "%999999", "-x", "25"}}) {
        const auto rejected = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_FALSE(rejected);
        const auto after = server.window(session->window);
        const auto copy_after = server.copy_mode(session->pane);
        const auto text_after = server.read_pane_text(session->pane);
        ASSERT_TRUE(after);
        ASSERT_TRUE(copy_after);
        ASSERT_TRUE(copy_after->mode);
        ASSERT_TRUE(copy_after->mode->selection);
        ASSERT_TRUE(text_after);
        EXPECT_EQ(after->revision, before->revision);
        EXPECT_EQ(after->pane, before->pane);
        EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
        EXPECT_EQ(copy_after->mode->selection->anchor, copy_before->mode->selection->anchor);
        EXPECT_EQ(copy_after->mode->selection->end, copy_before->mode->selection->end);
        EXPECT_EQ(copy_after->mode->lines, copy_before->mode->lines);
        EXPECT_EQ(text_after->revision, text_before->revision);
        EXPECT_EQ(server.panes(session->window)->front().columns, 26U);
        EXPECT_EQ(server.panes(session->window)->front().rows, 9U);
        EXPECT_EQ(server.window_links(other->id)->back().id, shared->id);
    }
}
} // namespace tmux_cxx
