#include "key_table/server_key_tables.hpp"
#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>

#include "client/client_key_input.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "key_table/key_binding_registry.hpp"
#include "pane/operations/resize_pane_command.hpp"
#include "pane/operations/select_pane_command.hpp"
#include "pane/operations/split_window_command.hpp"
#include "pane/operations/toggle_pane_zoom_key_binding.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/control_client.hpp"
#include "support/descriptor_limit_guard.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace tmux_cxx {
/** @brief Stock resize and prefix-z require the same mutations and target queries.
 */
TEST(WindowZoomCommands, DependenciesRequireEveryResizeOperation) {
    const std::array<std::optional<protocol::native::OperationId>, 9> omissions{
        std::nullopt,
        ResizePane::description.id,
        ResizePaneTo::description.id,
        TogglePaneZoom::description.id,
        ListClients::description.id,
        ListSessions::description.id,
        ListWindowLinks::description.id,
        ListPanes::description.id,
        ReadSessionWindowSelection::description.id};
    for (const auto omitted : omissions) {
        protocol::native::OperationRegistry operations;
        if (omitted != ListClients::description.id) {
            ASSERT_TRUE(operations.add<ListClients>());
        }
        if (omitted != ListSessions::description.id) {
            ASSERT_TRUE(operations.add<ListSessions>());
        }
        if (omitted != ListWindowLinks::description.id) {
            ASSERT_TRUE(operations.add<ListWindowLinks>());
        }
        if (omitted != ListPanes::description.id) {
            ASSERT_TRUE(operations.add<ListPanes>());
        }
        if (omitted != ResizePane::description.id) {
            ASSERT_TRUE(operations.add<ResizePane>());
        }
        if (omitted != ResizePaneTo::description.id) {
            ASSERT_TRUE(operations.add<ResizePaneTo>());
        }
        if (omitted != TogglePaneZoom::description.id) {
            ASSERT_TRUE(operations.add<TogglePaneZoom>());
        }
        if (omitted != ReadSessionWindowSelection::description.id) {
            ASSERT_TRUE(operations.add<ReadSessionWindowSelection>());
        }
        const auto native = std::move(operations).freeze();
        ASSERT_TRUE(native);
        commands::CommandRegistry commands;
        ASSERT_TRUE(commands.add<ResizePaneCommand>());
        const auto command_catalog = std::move(commands).freeze(*native);
        EXPECT_EQ(command_catalog.has_value(), !omitted);
        key_table::KeyBindingRegistry keys;
        ASSERT_TRUE(keys.add<TogglePaneZoomKeyBinding>());
        if (command_catalog) {
            EXPECT_TRUE(std::move(keys).freeze(*command_catalog));
        }
    }
    namespace stock = protocol::tmux;
    for (const auto mode : {stock::ConnectionMode::command, stock::ConnectionMode::control,
                            stock::ConnectionMode::interactive}) {
        const auto forward = stock::TmuxCompatibilityPolicy{}.assess(
            stock::legacy_profile, stock::ProtocolDirection::stock_client_to_cxx_server, mode);
        EXPECT_TRUE(
            std::ranges::contains(forward.quirks, "layout_requests_validate_before_effects"));
        EXPECT_TRUE(std::ranges::contains(forward.quirks, "zoom_resize_commits_final_geometry"));
        const auto reverse = stock::TmuxCompatibilityPolicy{}.assess(
            stock::legacy_profile, stock::ProtocolDirection::cxx_client_to_stock_server, mode);
        EXPECT_FALSE(
            std::ranges::contains(reverse.quirks, "layout_requests_validate_before_effects"));
        EXPECT_FALSE(std::ranges::contains(reverse.quirks, "zoom_resize_commits_final_geometry"));
        stock::StockConnectionCompatibility retained;
        retained.mode = mode;
        stock::retain_protocol_quirks(forward, retained);
        EXPECT_TRUE(
            std::ranges::contains(retained.quirks, "layout_requests_validate_before_effects"));
        EXPECT_TRUE(std::ranges::contains(retained.quirks, "zoom_resize_commits_final_geometry"));
    }
}

/** @brief Exact zoom commands preserve current zoom, transfer it only with -Z, and reject mixed
 * forms before effects. */
TEST(WindowZoomCommands, ExplicitTargetsPreserveSelectionAndRejectAmbiguity) {
    Server server;
    const auto session = server.create_session("zoom-command", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const std::string first_target = "%" + std::to_string(session->pane.value);
    const std::string second_target = "%" + std::to_string(second->id.value);
    const std::vector<std::string> zoom_first{"resizep", "-Z", "-t", first_target};
    const auto arguments = commands::CommandArguments::parse(
        *ResizePaneCommand::description.arguments, std::span(zoom_first).subspan(1));
    ASSERT_TRUE(arguments);
    const auto parsed = ResizePaneCommand::read(*arguments);
    ASSERT_TRUE(parsed);
    EXPECT_TRUE(std::holds_alternative<ResizePaneCommand::ZoomToggle>(parsed->adjustment));
    ASSERT_TRUE(parsed->target);
    EXPECT_EQ(std::get<PaneId>(*parsed->target), session->pane);
    const auto zoomed = catalogs->stock_commands.invoke(invocation, zoom_first);
    ASSERT_TRUE(zoomed);
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*zoomed);
    ASSERT_NE(outcome, nullptr);
    EXPECT_TRUE(outcome->output.empty());
    EXPECT_EQ(outcome->continuation, commands::ClientContinuation::unchanged);
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    EXPECT_FALSE(command_context.current);
    const std::vector<std::string> unzoom_other{"resize-pane", "-t", second_target, "-Z"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, unzoom_other));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    const std::vector<std::string> preserve_other{"selectp", "-Z", "-t", second_target};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, preserve_other));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.window(session->window)->pane, second->id);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, unzoom_other));
    const auto before_current = server.window(session->window)->revision;
    const std::vector<std::string> current{"select-pane", "-t", second_target};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, current));
    EXPECT_EQ(server.window_zoom(session->window)->pane, second->id);
    EXPECT_EQ(server.window(session->window)->revision, before_current);
    const std::vector<std::string> preserve_first{"select-pane", "-t", first_target, "-Z"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, preserve_first));
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    const std::vector<std::string> default_selection{"select-pane", "-Z"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, default_selection));
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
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
    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"resize-pane", "-Z", "-t"},
          {"resize-pane", "-Z", "-t", first_target, "-x", "20"},
          {"resize-pane", "-y", "10", "-t", first_target, "-Z"},
          {"resize-pane", "-R", "-t", first_target, "-Z"},
          {"resize-pane", "-Z", "-t", first_target, "-L"},
          {"resize-pane", "-Z", "-t", first_target, "2"},
          {"resize-pane", "-Z", "-t", first_target, "extra"},
          {"resize-pane", "-Z", "-t", "%0"},
          {"resize-pane", "-Z", "-t", "%999999"},
          {"select-pane", "-Z", "-t"},
          {"select-pane", "-Z", "-t", first_target, "-Z"},
          {"select-pane", "-Z", "-t", first_target, "-R"},
          {"select-pane", "-Z", "-t", first_target, "-x", "20"},
          {"select-pane", "-Z", "-t", first_target, "extra"},
          {"select-pane", "-t", first_target, "-t", second_target},
          {"select-pane", "-Z", "-t", "%999999"},
          {"split-window", "-Z", "-Z", "-t", first_target},
          {"split-window", "-Z", "-h", "-v", "-t", first_target},
          {"split-window", "-Z", "-t", first_target, "extra", "extra"}}) {
        const auto rejected = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
        EXPECT_EQ(server.window(session->window)->revision, before->revision);
        EXPECT_EQ(server.window(session->window)->pane, before->pane);
        const auto copy_after = server.copy_mode(session->pane);
        ASSERT_TRUE(copy_after);
        ASSERT_TRUE(copy_after->mode);
        ASSERT_TRUE(copy_after->mode->selection);
        EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
        EXPECT_EQ(copy_after->mode->selection->anchor, copy_before->mode->selection->anchor);
        EXPECT_EQ(copy_after->mode->selection->end, copy_before->mode->selection->end);
        EXPECT_EQ(copy_after->mode->lines, copy_before->mode->lines);
        EXPECT_EQ(server.read_pane_text(session->pane)->revision, text_before->revision);
    }
    const std::vector<std::string> failed_split{"split-window", "-Z",         "-h",
                                                "-t",           first_target, "/bin/cat"};
    test::DescriptorLimitGuard limit;
    ASSERT_TRUE(limit.block_allocation());
    const auto failed = catalogs->stock_commands.invoke(invocation, failed_split);
    ASSERT_TRUE(limit.restore());
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, TmuxErrorCode::io);
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    EXPECT_EQ(server.window(session->window)->revision, before->revision);
    const auto after_failed_split = server.copy_mode(session->pane);
    ASSERT_TRUE(after_failed_split);
    ASSERT_TRUE(after_failed_split->mode);
    ASSERT_TRUE(after_failed_split->mode->selection);
    EXPECT_EQ(after_failed_split->display_revision, copy_before->display_revision);
    EXPECT_EQ(after_failed_split->mode->selection->anchor, copy_before->mode->selection->anchor);
    EXPECT_EQ(after_failed_split->mode->selection->end, copy_before->mode->selection->end);
    EXPECT_EQ(after_failed_split->mode->lines, copy_before->mode->lines);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, current));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.window(session->window)->pane, second->id);
    const std::vector<std::string> split{"splitw", "-Z", "-h", "-t", second_target, "/bin/cat"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, split));
    const auto new_pane = server.window(session->window)->pane;
    EXPECT_NE(new_pane, session->pane);
    EXPECT_NE(new_pane, second->id);
    EXPECT_EQ(server.window_zoom(session->window)->pane, new_pane);
    const std::vector<std::string> default_split{"-v", "-t", first_target, "-Z"};
    const auto parsed_split = SplitWindowCommand::read(default_split);
    ASSERT_TRUE(parsed_split);
    ASSERT_TRUE(parsed_split->target);
    EXPECT_EQ(std::get<PaneId>(*parsed_split->target), session->pane);
    EXPECT_EQ(parsed_split->orientation, PaneSplitOrientation::top_bottom);
    EXPECT_EQ(parsed_split->command, "/bin/sh");
    EXPECT_TRUE(parsed_split->zoom_new_pane);
}

/** @brief Prefix-z queues a zoom toggle before retaining and retrying its program suffix.
 */
TEST(WindowZoomCommands, PrefixZoomYieldsBeforeBackpressuredSuffix) {
    Server server;
    const auto session = server.create_session("zoom-input", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.select_pane(session->pane));
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    EXPECT_TRUE(ServerKeyTables::borrow(server).contains("prefix", key_table::KeyCode{'z'}));
    ClientKeyInput input;
    const auto capacity = input.read_capacity();
    constexpr SessionPrefixKeys prefixes{key_table::control_key('b'), std::nullopt};
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    ASSERT_TRUE(input.append("\x02zxy"));
    const auto zoomed = input.route_pending(server, *client, selection, prefixes, 0,
                                            ServerKeyTables::borrow(server));
    ASSERT_TRUE(zoomed);
    EXPECT_EQ(*zoomed, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(input.read_capacity(), capacity - 2);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    const auto blocked = input.route_pending(server, *client, selection, prefixes, 0,
                                             ServerKeyTables::borrow(server));
    ASSERT_TRUE(blocked);
    EXPECT_EQ(*blocked, key_table::KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), capacity - 2);
    const auto admitted = input.route_pending(server, *client, selection, prefixes, 2,
                                              ServerKeyTables::borrow(server));
    ASSERT_TRUE(admitted);
    EXPECT_EQ(*admitted, key_table::KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), capacity);
    ASSERT_TRUE(input.append("\x02z"));
    const auto restored = input.route_pending(server, *client, selection, prefixes, 0,
                                              ServerKeyTables::borrow(server));
    ASSERT_TRUE(restored);
    EXPECT_EQ(*restored, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
}
} // namespace tmux_cxx
