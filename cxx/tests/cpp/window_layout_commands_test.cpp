#include "client/client_key_input.hpp"
#include "client/client_terminal_routing.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "key_table/key_binding_registry.hpp"
#include "key_table/server_key_tables.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/control_client.hpp"
#include "window/operations/new_window_command.hpp"
#include "window/operations/next_layout_command.hpp"
#include "window/operations/previous_layout_command.hpp"
#include "window/operations/select_layout_command.hpp"
#include "window/register_key_bindings.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/window/operations/create_window.hpp>
#include <tmux_cxx/window/operations/read_window.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <array>
#include <gtest/gtest.h>
#include <poll.h>
#include <pty.h>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace tmux_cxx {
namespace {
constexpr SessionPrefixKeys default_prefixes{
    key_table::control_key('b'), std::nullopt}; ///< Default prefix for isolated routing witnesses.
}

/** @brief Layout commands and their default keys require every declared lookup and operation. */
TEST(WindowLayoutCommands, DependenciesRejectIncompleteCatalogs) {
    const std::array<std::optional<protocol::native::OperationId>, 8> omissions{
        std::nullopt,
        ListClients::description.id,
        ListSessions::description.id,
        ListWindowLinks::description.id,
        ListPanes::description.id,
        SelectLayout::description.id,
        NextLayout::description.id,
        PreviousLayout::description.id};
    for (const auto omitted : omissions) {
        protocol::native::OperationRegistry operations;
        ASSERT_TRUE(operations.add<CreateWindow>());
        ASSERT_TRUE(operations.add<ReadWindow>());
        ASSERT_TRUE(operations.add<SelectWindow>());
        if (omitted != ListClients::description.id) {
            ASSERT_TRUE(operations.add<ListClients>());
        }
        if (omitted != ListPanes::description.id) {
            ASSERT_TRUE(operations.add<ListPanes>());
        }
        if (omitted != ListSessions::description.id) {
            ASSERT_TRUE(operations.add<ListSessions>());
        }
        if (omitted != ListWindowLinks::description.id) {
            ASSERT_TRUE(operations.add<ListWindowLinks>());
        }
        if (omitted != SelectLayout::description.id) {
            ASSERT_TRUE(operations.add<SelectLayout>());
        }
        if (omitted != NextLayout::description.id) {
            ASSERT_TRUE(operations.add<NextLayout>());
        }
        if (omitted != PreviousLayout::description.id) {
            ASSERT_TRUE(operations.add<PreviousLayout>());
        }
        const auto native = std::move(operations).freeze();
        ASSERT_TRUE(native);
        /** @brief Verify one frozen command rejects only its own missing native dependencies. */
        const auto verify = [&]<class Command>(bool required) {
            commands::CommandRegistry registry;
            ASSERT_TRUE(registry.add<Command>());
            const auto frozen = std::move(registry).freeze(*native);
            EXPECT_EQ(frozen.has_value(), !required);
            if (!frozen) {
                EXPECT_EQ(frozen.error().code, TmuxErrorCode::invalid_argument);
            }
        };
        const bool lookup_missing =
            omitted == ListClients::description.id || omitted == ListSessions::description.id ||
            omitted == ListWindowLinks::description.id || omitted == ListPanes::description.id;
        verify.template operator()<NextLayoutCommand>(lookup_missing ||
                                                      omitted == NextLayout::description.id);
        verify.template operator()<PreviousLayoutCommand>(
            lookup_missing || omitted == PreviousLayout::description.id);
        verify.template operator()<SelectLayoutCommand>(omitted.has_value());
        key_table::KeyBindingRegistry keys;
        ASSERT_TRUE(register_window_key_bindings(keys));
        commands::CommandRegistry key_commands;
        ASSERT_TRUE(key_commands.add<NewWindowCommand>());
        ASSERT_TRUE(key_commands.add<NextLayoutCommand>());
        const auto command_catalog = std::move(key_commands).freeze(*native);
        EXPECT_EQ(command_catalog.has_value(),
                  !lookup_missing && omitted != NextLayout::description.id);
        if (command_catalog) {
            EXPECT_TRUE(std::move(keys).freeze(*command_catalog));
        }
    }
}

/** @brief Reused layout definitions preserve queued membership and inactive pane defaults across
 * independent window admissions. */
TEST(WindowLayoutCommands, OmittedTargetsResolveForEachAdmission) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog,
        "select-layout even-vertical; previous-layout; next-layout; selectl -p; "
        "select-layout -n; display-message -p '#{session_name}:#{window_index}:#{pane_index}'");
    ASSERT_TRUE(list) << list.error().message;
    const auto source = server.create_session("layout-source", "/bin/cat");
    const auto other = server.create_session("layout-default", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto source_active =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto other_active =
        server.split_pane(other->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(source_active && other_active && shared);
    /** @brief Pair an admission's exact target with its independent active pane and output. */
    struct Case {
        commands::CommandTarget target; ///< Queued membership and inactive pane.
        PaneId active;                  ///< Shared selection that layout changes must preserve.
        std::string_view location; ///< Expected suffix context independent of active selection.
    };
    const std::array cases{Case{{other->id, shared->id, source->window, source->pane},
                                source_active->id,
                                "layout-default:7:0\n"},
                           Case{{other->id, other->link, other->window, other->pane},
                                other_active->id,
                                "layout-default:0:0\n"}};
    for (const auto &sample : cases) {
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, {std::nullopt, sample.target},
                                  commands::CommandSource::submitted));
        for (const bool vertical : {true, false, true, false, true}) {
            const auto event = queue.advance_one(server, &catalog);
            ASSERT_TRUE(event && event->outcome);
            const auto panes = server.panes(sample.target.window);
            ASSERT_TRUE(panes);
            ASSERT_EQ(panes->size(), 2U);
            EXPECT_EQ(panes->front().left == panes->back().left, vertical);
            EXPECT_EQ(panes->front().top == panes->back().top, !vertical);
            EXPECT_EQ(server.window(sample.target.window)->pane, sample.active);
        }
        const auto context = queue.advance_one(server, &catalog);
        ASSERT_TRUE(context && context->outcome);
        EXPECT_EQ(context->outcome->output, sample.location);
        EXPECT_TRUE(queue.empty());
    }
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
}

/** @brief Stock spellings and cycle flags select the shared linked window without ambiguous
 * effects.
 */
TEST(WindowLayoutCommands, AliasesAndFlagsResolveSharedWindow) {
    Server server;
    const auto session = server.create_session("layout-command", "/bin/cat");
    const auto other = server.create_session("layout-other", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    const auto split =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(split);
    const auto shared = server.link_window(session->window, other->id, 7);
    ASSERT_TRUE(shared);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const std::string target = "layout-other:7";
    /** @brief Pair one stock argument sequence with the arrangement it must select. */
    struct Case {
        std::vector<std::string> arguments; ///< Complete invocation through the immutable catalog.
        bool vertical;                      ///< Expected split into rows rather than columns.
    };
    const std::array cases{Case{{"next-layout", "-t", target}, true},
                           Case{{"nextl", "-t", target}, true},
                           Case{{"previous-layout", "-t", target}, false},
                           Case{{"prevl", "-t", target}, false},
                           Case{{"select-layout", "-n", "-t", target}, true},
                           Case{{"selectl", "-t", target, "-n"}, true},
                           Case{{"select-layout", "-p", "-t", target}, false},
                           Case{{"selectl", "-t", target, "-p"}, false},
                           Case{{"selectl", "-t", target, "even-vertical"}, true}};
    for (const auto &test : cases) {
        ASSERT_TRUE(server.select_layout(session->window, test.vertical
                                                              ? WindowLayoutPreset::even_horizontal
                                                              : WindowLayoutPreset::even_vertical));
        const auto result = catalogs->stock_commands.invoke(invocation, test.arguments);
        ASSERT_TRUE(result) << (result ? "" : result.error().message);
        const auto *outcome = std::get_if<commands::CommandOutcome>(&*result);
        ASSERT_NE(outcome, nullptr);
        EXPECT_TRUE(outcome->output.empty());
        EXPECT_EQ(outcome->continuation, commands::ClientContinuation::unchanged);
        const auto panes = server.panes(session->window);
        ASSERT_TRUE(panes);
        ASSERT_EQ(panes->size(), 2U);
        EXPECT_EQ(panes->front().id, session->pane);
        EXPECT_EQ(panes->back().id, split->id);
        if (test.vertical) {
            EXPECT_EQ(panes->front().left, 0U);
            EXPECT_EQ(panes->back().left, 0U);
            EXPECT_GT(panes->back().top, panes->front().top);
        } else {
            EXPECT_EQ(panes->front().top, 0U);
            EXPECT_EQ(panes->back().top, 0U);
            EXPECT_GT(panes->back().left, panes->front().left);
        }
        EXPECT_EQ(server.window(session->window)->pane, split->id);
        EXPECT_EQ(server.window(other->window)->pane, other->pane);
    }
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
         {std::vector<std::string>{"next-layout", "-t"},
          {"next-layout", "-t", "layout-other"},
          {"next-layout", "-t", target, "extra"},
          {"previous-layout", "-x", "-t", target},
          {"previous-layout", "-t", target, "-t", target},
          {"select-layout", "-n", "-p", "-t", target},
          {"select-layout", "-n", "-t", target, "even-vertical"},
          {"select-layout", "-t", target, "-n", "-p"},
          {"select-layout", "-t", target, "unknown-preset"},
          {"select-layout", "-t", target, "-x"},
          {"select-layout", "-t", "layout-other", "-n"},
          {"select-layout", "-n", "-p"},
          {"next-layout", "-t", "layout-other:999"},
          {"previous-layout", "-t", "absent:0"}}) {
        const auto result = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_FALSE(result);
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
        EXPECT_EQ(server.window_links(other->id)->back().id, shared->id);
    }
}

/** @brief Prefix-Space yields before its suffix and retains one allowance across layout changes.
 */
TEST(WindowLayoutCommands, PrefixSpaceSharesRoutingAllowance) {
    Server server;
    const auto session = server.create_session("layout-budget", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    EXPECT_TRUE(ServerKeyTables::borrow(server).contains("prefix", key_table::KeyCode{' '}));
    ClientKeyInput input;
    const auto capacity = input.read_capacity();
    std::string burst;
    for (unsigned int index = 0; index < 33; ++index) {
        burst.append("\x02 ");
    }
    burst.push_back('Z');
    ASSERT_TRUE(input.append(burst));
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    for (unsigned int index = 0; index < 32; ++index) {
        const auto before = server.window(session->window);
        ASSERT_TRUE(before);
        const auto effect = input.route_pending(server, *client, selection, default_prefixes, 0,
                                                ServerKeyTables::borrow(server));
        ASSERT_TRUE(effect);
        EXPECT_EQ(*effect, key_table::KeyBindingEffect::client_commands_admitted);
        EXPECT_EQ(server.window(session->window)->revision, before->revision);
        EXPECT_EQ(input.read_capacity(), capacity - (burst.size() - 2 * (index + 1)));
        ASSERT_TRUE(test::advance_client_commands(server, *client));
        EXPECT_GT(server.window(session->window)->revision, before->revision);
    }
    const auto window = server.window(session->window);
    ASSERT_TRUE(window);
    EXPECT_TRUE(input.routing_deferred());
    const auto exhausted = input.route_pending(server, *client, selection, default_prefixes, 0,
                                               ServerKeyTables::borrow(server));
    ASSERT_TRUE(exhausted);
    EXPECT_EQ(*exhausted, key_table::KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), capacity - 3);
    EXPECT_EQ(server.window(session->window)->revision, window->revision);
    input.begin_routing_turn();
    const auto resumed = input.route_pending(server, *client, selection, default_prefixes, 0,
                                             ServerKeyTables::borrow(server));
    ASSERT_TRUE(resumed);
    EXPECT_EQ(*resumed, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.window(session->window)->revision, window->revision);
    EXPECT_EQ(input.read_capacity(), capacity - 1);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_GT(server.window(session->window)->revision, window->revision);
    const auto blocked = input.route_pending(server, *client, selection, default_prefixes, 0,
                                             ServerKeyTables::borrow(server));
    ASSERT_TRUE(blocked);
    EXPECT_EQ(*blocked, key_table::KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), capacity - 1);
    const auto admitted = input.route_pending(server, *client, selection, default_prefixes, 1,
                                              ServerKeyTables::borrow(server));
    ASSERT_TRUE(admitted);
    EXPECT_EQ(*admitted, key_table::KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), capacity);
}

/** @brief Actual terminal routing resumes mode controls and program bytes after a layout key. */
TEST(WindowLayoutCommands, LayoutEffectReresolvesTerminalSuffix) {
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    Server server;
    const auto session = server.create_session("layout-route", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::legacy_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::command);
    ASSERT_TRUE(StockClientLifecycle::identify_terminal(
        server, *client, posix::OwnedFd(::dup(slave_owner.get())),
        posix::OwnedFd(::dup(slave_owner.get())), std::move(compatibility)));
    ASSERT_TRUE(server.attach_client(*client, session->id));
    const auto before = server.window(session->window);
    const auto text_before = server.read_pane_text(session->pane);
    ASSERT_TRUE(before);
    ASSERT_TRUE(text_before);
    EXPECT_FALSE(text_before->input_pending);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    constexpr std::string_view bytes = "\x02 \x02[qxy";
    ASSERT_EQ(::write(master_owner.get(), bytes.data(), bytes.size()),
              static_cast<ssize_t>(bytes.size()));

    EXPECT_EQ(test::route_client_io(server, *client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);

    EXPECT_GT(server.window(session->window)->revision, before->revision);
    const auto copy = server.copy_mode(session->pane);
    const auto text = server.read_pane_text(session->pane);
    ASSERT_TRUE(copy);
    ASSERT_TRUE(text);
    EXPECT_FALSE(copy->mode);
    EXPECT_TRUE(text->input_pending);
    EXPECT_EQ(server.clients().front().session, session->id);
    const auto routes = ClientTerminalRouting::capture(server);
    ASSERT_EQ(routes.size(), 1U);
    EXPECT_FALSE(routes.front().key_routing_deferred);
    EXPECT_FALSE(routes.front().key_deadline);
}
} // namespace tmux_cxx
