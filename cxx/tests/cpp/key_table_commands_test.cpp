#include "client/operations/select_client_key_table_command.hpp"
#include "commands/command_list.hpp"
#include "commands/command_registry.hpp"
#include "key_table/operations/bind_key_command.hpp"
#include "key_table/operations/list_keys_command.hpp"
#include "key_table/operations/unbind_key_command.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <poll.h>
#include <stdlib.h>
#include <unistd.h>

namespace tmux_cxx {
namespace {
/** @brief Execute one registered key command and require an immediate result. */
Result<std::string> key_command(Server &server, std::initializer_list<std::string> arguments,
                                commands::CommandContext context = {}) {
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    commands::CommandInvocation invocation{server, context, &catalog};
    auto reply = catalog.invoke(invocation, std::vector<std::string>(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*reply);
    if (!outcome)
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, "key command suspended"});
    return outcome->output;
}
} // namespace

/** @brief Missing native dependencies reject stock command publication before clients can submit
 * work. */
TEST(KeyTableCommands, RequiresSharedOperationPrerequisites) {
    protocol::native::OperationRegistry empty;
    ASSERT_TRUE(empty.add<ListClients>());
    const auto operations = std::move(empty).freeze();
    ASSERT_TRUE(operations);
    /** @brief Prove each adapter's declared native dependency prevents an incomplete catalog. */
    const auto check = [&]<class Command>() {
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<Command>());
        EXPECT_FALSE(std::move(registry).freeze(*operations));
    };
    check.template operator()<BindKeyCommand>();
    check.template operator()<UnbindKeyCommand>();
    check.template operator()<ListKeysCommand>();
    check.template operator()<SelectClientKeyTableCommand>();
}

/** @brief Complete bodies replace atomically, preserve packed argument boundaries, and expose
 * deterministic singleton output. */
TEST(KeyTableCommands, RetainsCompleteBodiesAndCanonicalInspection) {
    Server server;
    ASSERT_TRUE(key_command(server, {"bind", "-nT", "custom", "-N", "description", "x", "setb",
                                     "-b", "value", "two words; literal"}));
    const auto before = key_command(server, {"lsk", "-Tcustom"});
    ASSERT_TRUE(before);
    EXPECT_EQ(*before, "bind-key  -T custom x set-buffer -b value \"two words; literal\"\n");
    const auto snapshot = server.key_tables();
    ASSERT_TRUE(snapshot);
    const auto table = std::ranges::find(snapshot->tables, "custom", &KeyTableSnapshot::name);
    ASSERT_NE(table, snapshot->tables.end());
    ASSERT_EQ(table->bindings.size(), 1U);
    EXPECT_EQ(table->bindings[0].note, "description");
    EXPECT_EQ(table->bindings[0].commands[0].arguments.back(), "two words; literal");
    EXPECT_FALSE(key_command(server, {"bind", "-Tcustom", "x", "missing-key-command"}));
    EXPECT_EQ(key_command(server, {"lsk", "-Tcustom"}), *before);
    ASSERT_TRUE(key_command(
        server, {"bind-key", "-Tcustom", "x", "setb -b value first; set-buffer -b second next"}));
    EXPECT_EQ(key_command(server, {"list-keys", "-T", "custom"}),
              "bind-key  -T custom x set-buffer -b value first \\; set-buffer -b second next\n");
    EXPECT_FALSE(server.read_paste_buffer("value"));
}

/** @brief Unsupported forms fail group preparation, while stock missing-table policy remains
 * distinct from native boolean removal. */
TEST(KeyTableCommands, RejectsUnsupportedSyntaxBeforeEffects) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    for (const std::string text :
         {"bind-key -r x 'set-buffer forbidden'", "bind-key Any 'set-buffer forbidden'",
          "bind-key MouseDown1Pane 'set-buffer forbidden'", "bind-key -N note x", "unbind-key -q x",
          "unbind-key -a x", "list-keys -1", "list-keys x", "list-keys -N",
          "switch-client -T root -t target", "switch-client"}) {
        SCOPED_TRACE(text);
        EXPECT_FALSE(commands::CommandList::from_control_text(
            catalog, "set-buffer -b forbidden first; " + text));
    }
    EXPECT_FALSE(server.read_paste_buffer("forbidden"));
    ASSERT_TRUE(key_command(server, {"bind-key", "-T", "custom", "x", "set-buffer first"}));
    ASSERT_TRUE(key_command(server, {"unbind-key", "-T", "custom", "y"}));
    ASSERT_TRUE(key_command(server, {"unbind-key", "-aT", "custom"}));
    EXPECT_FALSE(key_command(server, {"unbind-key", "-T", "custom", "x"}));
    EXPECT_FALSE(key_command(server, {"unbind-key", "-aT", "custom"}));
    ASSERT_TRUE(key_command(server, {"unbind-key", "-a"}));
    EXPECT_TRUE(key_command(server, {"unbind-key", "x"}));
}

/** @brief Client selection ignores queued pane targets, resolves exact terminals, and preserves
 * selected tables after an invalid explicit client. */
TEST(KeyTableCommands, SelectsAttachedClientsIndependentlyOfPaneTargets) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto caller = test::attach_terminal(server, first->id);
    const auto other = test::attach_terminal(server, second->id);
    ASSERT_TRUE(caller && other);
    ASSERT_TRUE(
        key_command(server, {"bind-key", "-T", "chosen", "x", "set-buffer -b selected caller"}));
    commands::CommandContext context;
    context.client = caller->client;
    context.current =
        commands::CommandTarget{second->id, second->link, second->window, second->pane};
    ASSERT_TRUE(key_command(server, {"switch-client", "-T", "chosen"}, context));
    ASSERT_EQ(::write(caller->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, caller->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "caller");
    ASSERT_TRUE(
        key_command(server, {"bind-key", "-T", "chosen", "x", "set-buffer -b selected explicit"}));
    std::array<char, 4096> path{};
    ASSERT_EQ(::ptsname_r(other->master.get(), path.data(), path.size()), 0);
    const std::string target = std::string{path.data()}.substr(5) + ':';
    ASSERT_TRUE(key_command(server, {"switchc", "-c", target, "-T", "chosen"}, context));
    EXPECT_FALSE(key_command(server, {"switch-client", "-c", "/dev/missing-terminal", "-T", "root"},
                             context));
    ASSERT_EQ(::write(other->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, other->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "explicit");
    EXPECT_EQ(server.clients()[0].session, first->id);
    EXPECT_EQ(server.clients()[1].session, second->id);
}
} // namespace tmux_cxx
