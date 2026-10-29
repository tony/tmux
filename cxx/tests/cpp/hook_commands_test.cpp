#include "client/stock_client_lifecycle.hpp"
#include "commands/command_catalog.hpp"
#include "commands/command_registry.hpp"
#include "hook/operations/set_hook_command.hpp"
#include "hook/operations/show_hooks_command.hpp"
#include "hook/register_operations.hpp"
#include "protocol/tmux/accepted_client_compatibility.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_activity.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <gtest/gtest.h>

namespace tmux_cxx {
namespace {
/** @brief Invoke registered hook syntax against live state and require immediate command output. */
Result<std::string> hook_command(Server &server, commands::CommandContext &context,
                                 std::initializer_list<std::string> arguments) {
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    commands::CommandInvocation invocation{server, context, &catalog};
    auto result = catalog.invoke(invocation, std::vector<std::string>(arguments));
    if (!result)
        return std::unexpected(result.error());
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*result);
    if (!outcome)
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, "hook assignment suspended"});
    return outcome->output;
}
} // namespace

/** @brief Reject hook command publication when any target-read prerequisite is absent. */
TEST(HookCommands, RequiresEveryTargetReadOperation) {
    using protocol::native::OperationId;
    for (const auto missing :
         {OperationId{}, ListClients::description.id, ListSessions::description.id,
          ListWindowLinks::description.id, ListPanes::description.id}) {
        protocol::native::OperationRegistry operations;
        ASSERT_TRUE(register_hook_operations(operations));
        /** @brief Omit exactly one target dependency while keeping all hook operations available.
         */
        const auto add = [&]<class Operation>() {
            if (Operation::description.id != missing)
                ASSERT_TRUE(operations.add<Operation>());
        };
        add.template operator()<ListClients>();
        add.template operator()<ListSessions>();
        add.template operator()<ListWindowLinks>();
        add.template operator()<ListPanes>();
        add.template operator()<ReadSessionWindowSelection>();
        add.template operator()<ReadWindow>();
        add.template operator()<ReadWindowLayout>();
        add.template operator()<ReadWindowZoom>();
        add.template operator()<ReadPaneStatus>();
        const auto catalog = std::move(operations).freeze();
        ASSERT_TRUE(catalog);
        /** @brief Validate each stock adapter independently against the same partial catalog. */
        const auto check = [&]<class Command>() {
            commands::CommandRegistry commands;
            ASSERT_TRUE(commands.add<Command>());
            const auto published = std::move(commands).freeze(*catalog);
            EXPECT_EQ(published.has_value(), missing == OperationId{});
            if (!published)
                EXPECT_EQ(published.error().code, TmuxErrorCode::invalid_argument);
        };
        check.template operator()<SetHookCommand>();
        check.template operator()<ShowHooksCommand>();
    }
}

/** @brief Explicit shared identities select the most recent containing session over invocation
 * context. */
TEST(HookCommands, ExplicitSharedTargetsChooseMostRecentSession) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto other = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(source && other);
    ASSERT_TRUE(server.link_window(source->window, other->id, 7));
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    const auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::legacy_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::control);
    ASSERT_TRUE(StockClientLifecycle::identify_command(server, *client, compatibility));
    ASSERT_TRUE(server.attach_client(*client, source->id));
    SessionActivity::record(server, other->id);
    commands::CommandContext context;
    context.client = *client;
    context.current =
        commands::CommandTarget{source->id, source->link, source->window, source->pane};
    ASSERT_TRUE(
        hook_command(server, context, {"set-hook", "session-renamed", "setb -b owner current"}));
    for (const auto &target :
         {"@" + std::to_string(source->window.value), "%" + std::to_string(source->pane.value)}) {
        ASSERT_TRUE(
            hook_command(server, context,
                         {"set-hook", "-t", target, "session-renamed", "setb -b owner recent"}));
        for (const auto &inspection : {target, std::string{"other"}})
            EXPECT_EQ(
                hook_command(server, context, {"show-hooks", "-t", inspection, "session-renamed"})
                    .value(),
                "session-renamed[0] set-buffer -b owner recent\n");
        ASSERT_TRUE(hook_command(server, context, {"set-hook", "-ut", target, "session-renamed"}));
        EXPECT_EQ(
            hook_command(server, context, {"show-hooks", "-t", "other", "session-renamed"}).value(),
            "");
        EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
                  "session-renamed[0] set-buffer -b owner current\n");
    }
}

/** @brief Stock inspection preserves absence, empty arrays, sparse indices, and canonical command
 * arguments. */
TEST(HookCommands, EmptyAndSparseAssignmentsMatchStockInspection) {
    Server server;
    const auto session = server.create_session("hooks", "/bin/cat");
    ASSERT_TRUE(session);
    commands::CommandContext context;
    const auto global = hook_command(server, context, {"show-hooks", "-g", "session-renamed"});
    ASSERT_TRUE(global) << global.error().message;
    EXPECT_EQ(*global, "session-renamed\n");
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(), "");
    EXPECT_FALSE(hook_command(server, context, {"set-hook", "session-renamed"}));
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "session-renamed", ""}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed\n");
    ASSERT_TRUE(hook_command(server, context,
                             {"set-hook", "-a", "session-renamed", "setb -b result 'two words'"}));
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "session-renamed[7]", ""}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed[0] set-buffer -b result \"two words\"\nsession-renamed[7] \n");
    ASSERT_TRUE(hook_command(server, context,
                             {"set-hook", "-a", "session-renamed[7]", "setb -b result second"}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed[7]"}).value(),
              "session-renamed[7] set-buffer -b result second\n");
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed[9]"}).value(),
              "session-renamed[9] \n");
    for (const auto index : {"session-renamed[0]", "session-renamed[7]"})
        ASSERT_TRUE(hook_command(server, context, {"set-hook", "-u", index}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed\n");
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "-u", "session-renamed"}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(), "");
    for (const auto body : {" ", "# comment"}) {
        ASSERT_TRUE(hook_command(server, context, {"set-hook", "session-renamed", body}));
        EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
                  "session-renamed[0] \n");
    }
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "-a", "session-renamed", ""}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed[0] \n");
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "-u", "session-renamed"}));
    ASSERT_TRUE(hook_command(server, context, {"set-hook", "-a", "session-renamed", ""}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed\n");
}

/** @brief Built-in scopes preserve linked windows and distinguish pane-local assignments from
 * global defaults. */
TEST(HookCommands, DeclarationScopeSelectsTheRealOwner) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto other = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(source && other);
    ASSERT_TRUE(server.link_window(source->window, other->id, 7));
    commands::CommandContext context;
    ASSERT_TRUE(
        hook_command(server, context,
                     {"set-hook", "-wt", "other:7", "session-renamed", "setb -b scope session"}));
    EXPECT_EQ(
        hook_command(server, context, {"show-hooks", "-t", "other", "session-renamed"}).value(),
        "session-renamed[0] set-buffer -b scope session\n");
    EXPECT_EQ(
        hook_command(server, context, {"show-hooks", "-t", "source", "session-renamed"}).value(),
        "");
    const auto pane = "%" + std::to_string(source->pane.value);
    const auto window = "@" + std::to_string(source->window.value);
    ASSERT_TRUE(hook_command(server, context,
                             {"set-hook", "-pt", pane, "window-renamed", "setb -b scope window"}));
    EXPECT_EQ(
        hook_command(server, context, {"show-hooks", "-t", "other:7", "window-renamed"}).value(),
        "window-renamed[0] set-buffer -b scope window\n");
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "-t", window, "window-renamed"}).value(),
              "window-renamed[0] set-buffer -b scope window\n");
    ASSERT_TRUE(hook_command(
        server, context,
        {"set-hook", "-gpt", "source:0.0", "pane-mode-changed", "setb -b scope pane"}));
    EXPECT_EQ(
        hook_command(server, context, {"show-hooks", "-pt", pane, "pane-mode-changed"}).value(),
        "pane-mode-changed[0] set-buffer -b scope pane\n");
    EXPECT_EQ(
        hook_command(server, context, {"show-hooks", "-t", window, "pane-mode-changed"}).value(),
        "");
    ASSERT_TRUE(hook_command(server, context,
                             {"set-hook", "-g", "pane-mode-changed", "setb -b scope global"}));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "-g", "pane-mode-changed"}).value(),
              "pane-mode-changed[0] set-buffer -b scope global\n");
}

/** @brief Invalid replacements preserve assignments and prepared commands resolve target names when
 * executed. */
TEST(HookCommands, RejectsBeforeMutationAndResolvesAtExecution) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    commands::CommandContext context;
    ASSERT_TRUE(
        hook_command(server, context,
                     {"set-hook", "-t", "before", "session-renamed", "setb -b retained original"}));
    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"set-hook", "session-renamed", "no-such-command"},
          {"set-hook", "session-renamed[2147483648]", ""},
          {"set-hook", "session-renamed[-1]", ""},
          {"set-hook", "unknown-hook", "setb -b retained changed"},
          {"set-hook", "-t", "missing", "session-renamed", "setb -b retained changed"}}) {
        commands::CommandInvocation invocation{server, context};
        EXPECT_FALSE(
            ServerApiCatalogs::borrow(server).stock_commands.invoke(invocation, arguments));
        EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
                  "session-renamed[0] set-buffer -b retained original\n");
    }
    const std::array arguments{std::string{"set-hook"}, std::string{"-t"}, std::string{"after"},
                               std::string{"session-renamed"},
                               std::string{"setb -b retained replacement"}};
    auto prepared = ServerApiCatalogs::borrow(server).stock_commands.prepare(arguments);
    ASSERT_TRUE(prepared);
    ASSERT_TRUE(server.rename_session(session->id, "after"));
    commands::CommandInvocation invocation{server, context};
    ASSERT_TRUE(prepared->execute(invocation));
    EXPECT_EQ(hook_command(server, context, {"show-hooks", "session-renamed"}).value(),
              "session-renamed[0] set-buffer -b retained replacement\n");
}

/** @brief Stock compatibility reports expose atomic hook assignment and surviving-zoom fidelity
 * changes. */
TEST(HookCommands, CompatibilityNamesTheAdaptations) {
    namespace tmux = protocol::tmux;
    for (const auto mode : {tmux::ConnectionMode::command, tmux::ConnectionMode::control,
                            tmux::ConnectionMode::interactive}) {
        const auto report = tmux::TmuxCompatibilityPolicy{}.assess(
            tmux::legacy_profile, tmux::ProtocolDirection::stock_client_to_cxx_server, mode);
        EXPECT_TRUE(
            std::ranges::contains(report.quirks, "hook_assignments_validate_before_effects"));
        EXPECT_TRUE(std::ranges::contains(report.quirks, "pane_exit_keeps_surviving_zoom"));
    }
}
} // namespace tmux_cxx
