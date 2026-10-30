#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "key_table/key_binding.hpp"
#include "key_table/server_key_tables.hpp"
#include "pane/operations/copy_mode_command.hpp"
#include "pane/operations/send_keys_command.hpp"
#include "pane/register_operations.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/control_client.hpp"
#include "support/pane_output.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx {
/** @brief Mode after-hooks use the explicit pane's recent membership and retained flags without
 * changing the caller's queued defaults. */
TEST(CopyModeCommands, AfterHooksRetainTargetFlagsAndCaller) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto recent = server.create_session("recent", "/bin/cat");
    ASSERT_TRUE(source && recent);
    const auto first = server.link_window(source->window, recent->id, 7);
    const auto selected = server.link_window(source->window, recent->id, 9);
    ASSERT_TRUE(first && selected);
    ASSERT_TRUE(server.select_window(selected->id));
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(split);
    for (const auto name : {"after-copy-mode", "after-send-keys"}) {
        ASSERT_TRUE(
            server.set_hook(SessionHooks{source->id}, name, "display-message -p wrong-owner"));
        ASSERT_TRUE(
            server.set_hook(SessionHooks{recent->id}, name,
                            "display-message -p '#{hook}|#{session_name}|#{window_index}|"
                            "#{pane_index}|#{hook_argument_0}|#{hook_flag_X}|"
                            "#{hook_flag_t_0}|#{hook_flag_t_1}|#{hook_flag_N}|#{hook_pane}'"));
    }
    const auto pane = "%" + std::to_string(source->pane.value);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "copy-mode -tignored -t" + pane + "; send -XX -N1 -N2 -t" + pane +
                     " cursor-left; display-message -p 'tail:#{session_name}:#{window_index}'");
    ASSERT_TRUE(list) << list.error().message;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list,
                              {std::nullopt, commands::CommandTarget{source->id, source->link,
                                                                     source->window, split->id}},
                              commands::CommandSource::submitted));
    std::string output;
    for (unsigned step = 0; !queue.empty() && step < 8; ++step) {
        const auto event = queue.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
        output += event->outcome->output;
    }
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(output, "after-copy-mode|recent|9|0|||ignored|" + pane +
                          "||\nafter-send-keys|recent|9|0|cursor-left|1|" + pane +
                          "||2|\ntail:source:0\n");
    EXPECT_TRUE(server.copy_mode(source->pane)->mode);
    EXPECT_FALSE(server.copy_mode(split->id)->mode);
    EXPECT_EQ(server.window(source->window)->pane, split->id);
    EXPECT_EQ(server.session_window_selection(source->id)->current_link, source->link);
}

/** @brief One prepared copy list resolves separate inactive and active pane targets without
 * consuming its action counts or replacing caller defaults. */
TEST(CopyModeCommands, ReusedDefinitionsResolvePaneTargetsAtExecution) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "copy-mode; send-keys -X history-top; send-keys -X -N 9 start-of-line; "
                 "send-keys -X begin-selection; send -X -N 2 cursor-right; "
                 "send-keys -X copy-selection-no-clear; "
                 "display-message -p '#{session_name}:#{window_index}:#{pane_index}'");
    ASSERT_TRUE(list) << list.error().message;
    ASSERT_TRUE(server.set_window_option(GlobalWindowOptions{}, "mode-keys", "emacs"));
    const auto source = server.create_session("copy-source", "printf 'alpha\\n'; exec /bin/cat");
    const auto other = server.create_session("copy-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto active = server.split_pane(source->pane, PaneSplitOrientation::left_right,
                                          "printf 'beta\\n'; exec /bin/cat");
    ASSERT_TRUE(shared && active);
    ASSERT_TRUE(test::await_pane_output(server, source->pane, "alpha"));
    ASSERT_TRUE(test::await_pane_output(server, active->id, "beta"));
    /** @brief Pair a live command target with its independently expected copy and context. */
    struct CopyCase {
        commands::CommandTarget target; ///< Membership and pane fixed for this admission.
        std::string_view copied;        ///< Expected two-character selection.
        std::string_view location;      ///< Expected unchanged suffix context.
    };
    const std::array cases{
        CopyCase{{other->id, shared->id, source->window, source->pane}, "al", "copy-other:7:0\n"},
        CopyCase{
            {source->id, source->link, source->window, active->id}, "be", "copy-source:0:1\n"}};
    std::size_t copies = 0;
    for (const auto &sample : cases) {
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, {std::nullopt, sample.target},
                                  commands::CommandSource::submitted));
        std::string output;
        for (unsigned step = 0; !queue.empty() && step < 16; ++step) {
            const auto event = queue.advance_one(server, &catalog);
            ASSERT_TRUE(event && event->outcome);
            output += event->outcome->output;
        }
        EXPECT_TRUE(queue.empty());
        EXPECT_EQ(output, sample.location);
        const auto mode = server.copy_mode(sample.target.pane);
        ASSERT_TRUE(mode && mode->mode && mode->mode->selection);
        EXPECT_EQ(mode->mode->selection->anchor.column, 0U);
        EXPECT_EQ(mode->mode->selection->end.column, 2U);
        const auto buffers = server.paste_buffers();
        ASSERT_TRUE(buffers);
        EXPECT_EQ(buffers->size(), ++copies);
        bool copied_expected = false;
        for (const auto &buffer : *buffers) {
            const auto bytes = server.read_paste_buffer(buffer.name);
            ASSERT_TRUE(bytes);
            copied_expected |= *bytes == sample.copied;
        }
        EXPECT_TRUE(copied_expected);
    }
    EXPECT_EQ(server.window(source->window)->pane, active->id);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
}

/** @brief A disconnected invoking client cannot enter or mutate copy mode through an explicit
 * pane target. */
TEST(CopyModeCommands, StaleClientCannotMutateExplicitTargets) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto session = server.create_session("copy-owner", "/bin/cat");
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(session && client);
    commands::CommandContext context{
        *client,
        commands::CommandTarget{session->id, session->link, session->window, session->pane}};
    commands::CommandInvocation invocation{server, context};
    StockClientLifecycle::disconnect(server, *client);
    const auto target = "%" + std::to_string(session->pane.value);
    const auto entered =
        catalog.invoke(invocation, std::vector<std::string>{"copy-mode", "-t", target});
    EXPECT_FALSE(entered);
    if (!entered)
        EXPECT_EQ(entered.error().code, TmuxErrorCode::not_found);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto selected = catalog.invoke(
        invocation, std::vector<std::string>{"send-keys", "-X", "-t", target, "begin-selection"});
    EXPECT_FALSE(selected);
    if (!selected)
        EXPECT_EQ(selected.error().code, TmuxErrorCode::not_found);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
}

/** @brief Copy command registration requires topology queries as well as native mode operations. */
TEST(CopyModeCommands, TargetQueriesAreStartupPrerequisites) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(register_pane_operations(operations));
    const auto native = std::move(operations).freeze();
    ASSERT_TRUE(native);
    commands::CommandRegistry entry;
    ASSERT_TRUE(entry.add<CopyModeCommand>());
    EXPECT_FALSE(std::move(entry).freeze(*native));
    commands::CommandRegistry actions;
    ASSERT_TRUE(actions.add<SendKeysCommand>());
    EXPECT_FALSE(std::move(actions).freeze(*native));
}

/** @brief Stock copy syntax rejects unsupported forms before selection or display freshness
 * changes. */
TEST(CopyModeCommands, CatalogActionsRejectMalformedSyntaxBeforeEffects) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("copy-commands", "/bin/cat");
    ASSERT_TRUE(session);
    commands::CommandContext command_context{};
    commands::CommandInvocation invocation{server, command_context};
    const auto target = "%" + std::to_string(session->pane.value);
    EXPECT_FALSE(commands::CommandList::from_control_text(
        catalogs->stock_commands, "copy-mode; send-keys -X unsupported-action"));
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(catalogs->stock_commands.invoke(
        invocation, std::vector<std::string>{"copy-mode", "-t", target}));
    ASSERT_TRUE(catalogs->stock_commands.invoke(
        invocation, std::vector<std::string>{"send-keys", "-X", "-t", target, "begin-selection"}));
    const auto selected = server.copy_mode(session->pane);
    ASSERT_TRUE(selected);
    ASSERT_TRUE(selected->mode);
    ASSERT_TRUE(selected->mode->selection);
    for (const auto &arguments : std::vector<std::vector<std::string>>{
             {"copy-mode", "-t"},
             {"copy-mode", "-u", "-t", target},
             {"send-keys", "-X", "-t"},
             {"send-keys", "-X", "-N", "0", "-t", target, "cursor-right"},
             {"send-keys", "-X", "-N", "4294967296", "-t", target, "cursor-right"},
             {"send-keys", "-XXQ", "-t", target, "cursor-right"},
             {"send-keys", "-X", "-t", target, "copy-pipe-and-cancel"},
             {"send-keys", "-X", "-t", target, "cursor-right", "extra"}}) {
        EXPECT_FALSE(catalogs->stock_commands.invoke(invocation, arguments));
        const auto retained = server.copy_mode(session->pane);
        ASSERT_TRUE(retained);
        ASSERT_TRUE(retained->mode);
        EXPECT_EQ(retained->display_revision, selected->display_revision);
        ASSERT_TRUE(retained->mode->selection);
        EXPECT_EQ(retained->mode->selection->anchor, selected->mode->selection->anchor);
    }
    ASSERT_TRUE(catalogs->stock_commands.invoke(
        invocation, std::vector<std::string>{"send", "-X", "-t", target, "cancel"}));
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    EXPECT_FALSE(catalogs->stock_commands.invoke(
        invocation, std::vector<std::string>{"send", "-X", "-t", target, "cancel"}));
}

/** @brief Queued mode keys retain vi Escape selection semantics and emacs cancellation.
 */
TEST(CopyModeKeyBindings, BasicDefaultsInvokeSharedPaneOperations) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    ASSERT_TRUE(server.set_window_option(GlobalWindowOptions{}, "mode-keys", "emacs"));
    const auto session = server.create_session("copy-keys", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    key_table::KeyBindingInvocation invocation{
        server, *client, {session->id, session->link, session->window, session->pane}};
    auto entered =
        ServerKeyTables::borrow(server).invoke("prefix", key_table::KeyCode{'['}, invocation);
    ASSERT_TRUE(entered);
    ASSERT_TRUE(*entered);
    EXPECT_EQ(**entered, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    ASSERT_TRUE(server.copy_mode(session->pane)->mode);
    auto begin =
        ServerKeyTables::borrow(server).invoke("copy-mode", key_table::KeyCode{0}, invocation);
    ASSERT_TRUE(begin);
    ASSERT_TRUE(*begin);
    EXPECT_EQ(**begin, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    ASSERT_TRUE(server.copy_mode(session->pane)->mode->selection);
    auto cleared =
        ServerKeyTables::borrow(server).invoke("copy-mode-vi", key_table::escape_key, invocation);
    ASSERT_TRUE(cleared);
    ASSERT_TRUE(*cleared);
    EXPECT_EQ(**cleared, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_TRUE(server.copy_mode(session->pane)->mode->selection);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    ASSERT_TRUE(server.copy_mode(session->pane)->mode);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
    EXPECT_FALSE(ServerKeyTables::borrow(server).contains("copy-mode-vi", key_table::KeyCode{'y'}));
    EXPECT_FALSE(ServerKeyTables::borrow(server).contains("copy-mode", key_table::KeyCode{13}));
    auto cancelled =
        ServerKeyTables::borrow(server).invoke("copy-mode", key_table::escape_key, invocation);
    ASSERT_TRUE(cancelled);
    ASSERT_TRUE(*cancelled);
    EXPECT_EQ(**cancelled, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_TRUE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(
        ServerKeyTables::borrow(server).invoke("prefix", key_table::KeyCode{'['}, invocation));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    ASSERT_TRUE(server.copy_mode(session->pane)->mode);
    auto copied =
        ServerKeyTables::borrow(server).invoke("copy-mode-vi", key_table::KeyCode{13}, invocation);
    ASSERT_TRUE(copied);
    ASSERT_TRUE(*copied);
    EXPECT_EQ(**copied, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_TRUE(server.copy_mode(session->pane)->mode);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    EXPECT_TRUE(server.paste_buffers()->empty());
}
} // namespace tmux_cxx
