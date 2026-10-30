#include "commands/command_list.hpp"
#include "commands/command_registry.hpp"
#include "configuration/server_startup_configuration.hpp"
#include "hook/server_hook_events.hpp"
#include "hook/server_hook_tables.hpp"
#include "pane/pane_hooks.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"
#include "session/session_hooks.hpp"
#include "window/window_hooks.hpp"
#include "window/window_size.hpp"

#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/rename_session.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <stdexcept>

namespace tmux_cxx {
namespace {
/** @brief Exercise real native wait ownership without changing stock wait-for's client rule. */
struct AwaitHookSignal {
    using Request =
        std::optional<std::string>; ///< Optional session name applied during resumption.
    static constexpr std::array operations{
        WaitForSignal::description.id, RenameSession::description.id}; ///< Native fixture effects.
    static constexpr commands::CommandDescription description{.name = "hook-test-wait",
                                                              .syntax = "hook-test-wait [name]",
                                                              .aliases = {},
                                                              .operations = operations};
    ///< Test-only adapter retained through ordinary command definitions.
    /** @brief Retain an optional rename for the fixed native-wait fixture. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (arguments.size() > 1)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "at most one name expected"});
        return arguments.empty() ? Request{} : Request{arguments.front()};
    }
    /** @brief Retain an actual wait registration until another operation signals its channel. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request name) {
        auto wait = WaitForSignal::execute(invocation.server, {"hook-release", std::nullopt});
        if (!wait)
            return std::unexpected(wait.error());
        /** @brief Apply the retained rename inside the actual resumption turn after readiness. */
        auto resume = [wait = std::move(*wait), name = std::move(name),
                       target =
                           invocation.context.current](commands::CommandInvocation &resumed) mutable
            -> Result<std::optional<commands::CommandOutcome>> {
            const auto ready = wait.poll();
            if (!ready)
                return std::unexpected(ready.error());
            if (!*ready)
                return std::optional<commands::CommandOutcome>{};
            if (name) {
                if (!target)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::not_found, "fixture requires a session target"});
                if (auto renamed = RenameSession::execute(resumed.server, {target->session, *name});
                    !renamed)
                    return std::unexpected(renamed.error());
            }
            return std::optional{
                commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
        };
        return commands::PendingCommand{std::nullopt, std::move(resume)};
    }
};

/** @brief Parse real registered hook commands or expose invalid fixture text immediately. */
commands::CommandList event_commands(const ServerApiCatalogs &catalogs, std::string_view text) {
    auto list = commands::CommandList::from_control_text(catalogs.stock_commands, text);
    if (!list)
        throw std::runtime_error(list.error().message);
    return std::move(*list);
}

/** @brief Drain finite server work without sleeping, retrying, or discarding command failures. */
std::vector<commands::CommandQueueEvent> finish_events(Server &server,
                                                       const ServerApiCatalogs &catalogs) {
    std::vector<commands::CommandQueueEvent> results;
    for (unsigned turn = 0; turn != 512 && !ServerCommandQueue::borrow(server).empty(); ++turn) {
        auto event = ServerCommandQueue::advance_one(server, catalogs.stock_commands);
        if (!event)
            throw std::runtime_error("hook fixture unexpectedly suspended");
        results.push_back(std::move(*event));
    }
    if (!ServerCommandQueue::borrow(server).empty())
        throw std::runtime_error("hook fixture did not terminate");
    return results;
}
} // namespace

/** @brief Keep closed-subject facts in display, enumeration, and filtering despite live fallback.
 */
TEST(HookEvents, FormatsRetainClosedSubjectAcrossReaders) {
    Server server;
    const auto &catalogs = ServerApiCatalogs::borrow(server);
    const auto original = server.create_session("original", "/bin/cat");
    const auto survivor = server.create_session("survivor", "/bin/cat");
    ASSERT_TRUE(original && survivor);
    finish_events(server, catalogs);
    ASSERT_TRUE(server.set_hook(
        GlobalSessionHooks{}, "session-closed",
        "display-message -p '#{hook}|#{hook_session}|#{hook_session_name}|#{session_name}'; "
        "list-sessions -F '#{hook_session_name}:#{session_name}'; "
        "list-windows -t survivor -F '#{hook_session_name}:#{window_index}' "
        "-f '#{==:#{hook},session-closed}'; "
        "list-panes -t survivor -F '#{hook_session_name}:#{pane_index}'; "
        "display-message -p -t missing '#{hook_session_name}|#{session_name}'; "
        "display-message -a -t missing"));
    ASSERT_TRUE(server.kill_session(original->id));
    const auto events = finish_events(server, catalogs);
    std::string output;
    for (const auto &event : events) {
        ASSERT_TRUE(event.outcome);
        output += event.outcome->output;
    }
    EXPECT_TRUE(output.starts_with(
        "session-closed|$" + std::to_string(original->id.value) +
        "|original|survivor\noriginal:survivor\noriginal:0\noriginal:0\noriginal|\n"));
    EXPECT_NE(output.find("hook=session-closed\n"), std::string::npos);
    EXPECT_NE(output.find("hook_session_name=original\n"), std::string::npos);
    EXPECT_EQ(output.find("hook_arguments="), std::string::npos);
}

/** @brief Commit a rename immediately but select its hook body only at ordered delivery. */
TEST(HookEvents, SelectsAssignmentsWhenDelivered) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    auto &queue = ServerCommandQueue::borrow(server);
    while (!queue.empty())
        ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    const auto original = commands::CommandList::from_control_text(
        catalogs->stock_commands, "set-buffer -b selected original");
    const auto replacement = commands::CommandList::from_control_text(
        catalogs->stock_commands, "set-buffer -b selected at-delivery");
    ASSERT_TRUE(original);
    ASSERT_TRUE(replacement);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *original));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_FALSE(server.read_paste_buffer("selected"));
    ASSERT_FALSE(queue.empty());
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *replacement));
    for (unsigned turn = 0; turn != 8 && !queue.empty(); ++turn) {
        const auto event = queue.advance_one(server, &catalogs->stock_commands);
        ASSERT_TRUE(event && event->outcome);
    }
    ASSERT_TRUE(queue.empty());
    const auto selected = server.read_paste_buffer("selected");
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, "at-delivery");
}

/** @brief Preserve created and closed subject facts while selecting a surviving hook owner. */
TEST(HookEvents, CreationAndClosureResolveIndependentLiveOwners) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto global =
        ServerHookTables::for_owner(server, GlobalSessionHooks{}, session_hooks::created);
    ASSERT_TRUE(global);
    ASSERT_TRUE((*global)->replace(session_hooks::created.name,
                                   event_commands(*catalogs, "set-buffer -b created yes")));
    const auto original = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(original);
    ASSERT_FALSE(ServerCommandQueue::borrow(server).empty());
    const auto created = finish_events(server, *catalogs);
    ASSERT_TRUE(server.read_paste_buffer("created"));
    ASSERT_FALSE(created.empty());
    ASSERT_TRUE(created.front().hook);
    EXPECT_EQ(std::get<SessionHookSubject>(created.front().hook->subject).name, "original");
    const auto survivor = server.create_session("survivor", "/bin/cat");
    ASSERT_TRUE(survivor);
    finish_events(server, *catalogs);
    const auto removed =
        ServerHookTables::for_owner(server, SessionHooks{original->id}, session_hooks::closed);
    const auto living =
        ServerHookTables::for_owner(server, SessionHooks{survivor->id}, session_hooks::closed);
    ASSERT_TRUE(removed && living);
    ASSERT_TRUE((*removed)->replace(session_hooks::closed.name,
                                    event_commands(*catalogs, "set-buffer -b closed removed")));
    ASSERT_TRUE((*living)->replace(session_hooks::closed.name,
                                   event_commands(*catalogs, "set-buffer -b closed survivor")));
    ASSERT_TRUE(server.kill_session(original->id));
    const auto later = server.create_session("later", "/bin/cat");
    ASSERT_TRUE(later);
    const auto later_table =
        ServerHookTables::for_owner(server, SessionHooks{later->id}, session_hooks::closed);
    ASSERT_TRUE(later_table);
    ASSERT_TRUE((*later_table)
                    ->replace(session_hooks::closed.name,
                              event_commands(*catalogs, "set-buffer -b closed wrong-later-owner")));
    const auto closed = finish_events(server, *catalogs);
    ASSERT_FALSE(closed.empty());
    ASSERT_TRUE(closed.front().hook);
    const auto &subject = std::get<SessionHookSubject>(closed.front().hook->subject);
    EXPECT_EQ(subject.id, original->id);
    EXPECT_EQ(subject.name, "original");
    const auto marker = server.read_paste_buffer("closed");
    ASSERT_TRUE(marker);
    EXPECT_EQ(*marker, "survivor");
}

/** @brief Keep selected waiting bodies while admitting external mutations during suspension. */
TEST(HookEvents, RetainsWaitingDefinitionsWithoutSuppressingOutsideMutations) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<AwaitHookSignal>());
    auto wait_catalog = std::move(registry).freeze(catalogs->native_operations);
    ASSERT_TRUE(wait_catalog);
    const auto wait = commands::CommandList::from_control_text(*wait_catalog, "hook-test-wait");
    ASSERT_TRUE(wait);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *wait));
    ASSERT_TRUE((*table)->set_member(session_hooks::renamed.name, 1,
                                     event_commands(*catalogs, "set-buffer -b retained original")));
    ASSERT_TRUE(server.rename_session(session->id, "first"));
    const auto selected = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(selected && selected->outcome);
    EXPECT_FALSE(selected->list_finished);
    const auto suspended = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(suspended);
    ASSERT_TRUE(suspended->outcome) << suspended->outcome.error().message;
    auto &queue = ServerCommandQueue::borrow(server);
    ASSERT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.suppresses_hook_events());
    ASSERT_TRUE(
        (*table)->replace(session_hooks::renamed.name,
                          event_commands(*catalogs, "set-buffer -b replacement delivered")));
    ASSERT_TRUE(server.rename_session(session->id, "second"));
    EXPECT_EQ(server.sessions().front().name, "second");
    ASSERT_TRUE(server.signal_wait_channel("hook-release"));
    const auto completed = finish_events(server, *catalogs);
    const auto retained = server.read_paste_buffer("retained");
    const auto replacement = server.read_paste_buffer("replacement");
    ASSERT_TRUE(retained && replacement);
    EXPECT_EQ(*retained, "original");
    EXPECT_EQ(*replacement, "delivered");
    EXPECT_EQ(std::ranges::count(completed, commands::CommandQueueEventKind::hook_event,
                                 &commands::CommandQueueEvent::kind),
              1);
}

/** @brief Suppress recursive server-event mutations while permitting client-queue hook mutations.
 */
TEST(HookEvents, SuppressionBelongsToTheExecutingServerQueue) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE((*table)->replace(
        session_hooks::renamed.name,
        event_commands(*catalogs,
                       "rename-session -t $" + std::to_string(session->id.value) + " nested")));
    ASSERT_TRUE(server.rename_session(session->id, "trigger"));
    const auto completed = finish_events(server, *catalogs);
    EXPECT_EQ(server.sessions().front().name, "nested");
    EXPECT_EQ(std::ranges::count(completed, commands::CommandQueueEventKind::hook_event,
                                 &commands::CommandQueueEvent::kind),
              1);
    ASSERT_FALSE(completed.empty());
    commands::CommandContext context;
    context.current =
        commands::CommandTarget{session->id, session->link, session->window, session->pane};
    context.hook = completed.front().hook;
    commands::CommandQueue client;
    ASSERT_TRUE(client.enqueue(
        event_commands(*catalogs,
                       "rename-session -t $" + std::to_string(session->id.value) + " client-hook"),
        std::move(context), commands::CommandSource::submitted));
    const auto client_event = client.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(client_event && client_event->outcome);
    ASSERT_FALSE(ServerCommandQueue::borrow(server).empty());
    const auto generated = finish_events(server, *catalogs);
    EXPECT_EQ(std::ranges::count(generated, commands::CommandQueueEventKind::hook_event,
                                 &commands::CommandQueueEvent::kind),
              1);
}

/** @brief Preserve queue-local event suppression when a waiting hook mutates during resumption. */
TEST(HookEvents, ResumedMutationsRetainExecutingQueueSuppression) {
    Server server;
    const auto &catalogs = ServerApiCatalogs::borrow(server);
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, catalogs);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<AwaitHookSignal>());
    auto catalog = std::move(registry).freeze(catalogs.native_operations);
    ASSERT_TRUE(catalog);
    const auto server_wait =
        commands::CommandList::from_control_text(*catalog, "hook-test-wait server-resumed");
    ASSERT_TRUE(server_wait);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *server_wait));
    ASSERT_TRUE(server.rename_session(session->id, "trigger"));
    auto &queue = ServerCommandQueue::borrow(server);
    const auto selected = queue.advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(selected && selected->outcome && selected->hook);
    const auto suspended = queue.advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(suspended && suspended->outcome && queue.waiting());
    EXPECT_FALSE(queue.suppresses_hook_events());
    EXPECT_FALSE(queue.advance_one(server, &catalogs.stock_commands));
    EXPECT_EQ(server.sessions().front().name, "trigger");
    ASSERT_TRUE(server.signal_wait_channel("hook-release"));
    const auto resumed = queue.advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_EQ(resumed->kind, commands::CommandQueueEventKind::resumed);
    EXPECT_EQ(server.sessions().front().name, "server-resumed");
    ASSERT_TRUE(queue.empty());
    EXPECT_FALSE(queue.suppresses_hook_events());

    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "session-renamed",
                                "set-buffer -b client-event delivered"));
    const auto client_wait =
        commands::CommandList::from_control_text(*catalog, "hook-test-wait client-resumed");
    ASSERT_TRUE(client_wait);
    commands::CommandContext context;
    context.current =
        commands::CommandTarget{session->id, session->link, session->window, session->pane};
    context.hook = selected->hook;
    commands::CommandQueue client;
    ASSERT_TRUE(
        client.enqueue(*client_wait, std::move(context), commands::CommandSource::submitted));
    const auto waiting = client.advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(waiting && waiting->outcome && client.waiting());
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(server.signal_wait_channel("hook-release"));
    const auto completed = client.advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(completed && completed->outcome);
    EXPECT_EQ(completed->kind, commands::CommandQueueEventKind::resumed);
    EXPECT_EQ(server.sessions().front().name, "client-resumed");
    EXPECT_TRUE(client.empty());
    const auto generated = finish_events(server, catalogs);
    EXPECT_EQ(std::ranges::count(generated, commands::CommandQueueEventKind::hook_event,
                                 &commands::CommandQueueEvent::kind),
              1);
    const auto delivered = server.read_paste_buffer("client-event");
    ASSERT_TRUE(delivered);
    EXPECT_EQ(*delivered, "delivered");
}

/** @brief Select surviving local assignments while retaining a removed session's captured facts. */
TEST(HookEvents, StaleCandidateFallsBackWithoutReplacingCapturedFacts) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto original = server.create_session("original", "/bin/cat");
    const auto survivor = server.create_session("survivor", "/bin/cat");
    ASSERT_TRUE(original && survivor);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{survivor->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE(
        (*table)->replace(session_hooks::renamed.name,
                          event_commands(*catalogs, "display-message -p '#{session_name}'")));
    ASSERT_TRUE(server.rename_session(original->id, "captured"));
    ASSERT_TRUE(server.kill_session(original->id));
    const auto completed = finish_events(server, *catalogs);
    ASSERT_FALSE(completed.empty());
    ASSERT_TRUE(completed.front().hook);
    const auto &subject = std::get<SessionHookSubject>(completed.front().hook->subject);
    EXPECT_EQ(subject.id, original->id);
    EXPECT_EQ(subject.name, "captured");
    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().name, "survivor");
    std::string output;
    for (const auto &event : completed)
        if (event.outcome)
            output += event.outcome->output;
    EXPECT_EQ(output, "survivor\n");
}

/** @brief Preserve committed effects, later members, and unrelated roots after a hook failure. */
TEST(HookEvents, FailurePrunesOnlyItsDefinitionAndRetainsDiagnostics) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE((*table)->set_member(
        session_hooks::renamed.name, 0,
        event_commands(*catalogs, "set-buffer -b first kept ; rename-session -t absent failure ; "
                                  "set-buffer -b skipped bad")));
    ASSERT_TRUE((*table)->set_member(session_hooks::renamed.name, 9,
                                     event_commands(*catalogs, "set-buffer -b later kept")));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    ASSERT_TRUE(ServerCommandQueue::borrow(server).enqueue(
        event_commands(*catalogs, "set-buffer -b unrelated kept"), {},
        commands::CommandSource::submitted));
    finish_events(server, *catalogs);
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_TRUE(server.read_paste_buffer("first"));
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_TRUE(server.read_paste_buffer("later"));
    EXPECT_TRUE(server.read_paste_buffer("unrelated"));
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics.front().error.code, TmuxErrorCode::not_found);
    EXPECT_EQ(std::get<SessionHookSubject>(diagnostics.front().invocation.subject).name,
              "committed");
}

/** @brief A completed failing hook cannot release startup's barrier or populate startup causes. */
TEST(HookEvents, CompletionAndDiagnosticsRemainSeparateFromStartup) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name,
                                  event_commands(*catalogs, "rename-session -t absent failure")));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    auto &startup = ServerStartupConfiguration::borrow(server);
    ASSERT_TRUE(startup.configure("/hook-event-fixture-missing.conf"));
    ASSERT_TRUE(
        startup.begin(ServerCommandQueue::borrow(server), catalogs->stock_commands, ClientId{91}));
    ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    const auto failed = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(failed && !failed->outcome && failed->list_finished);
    EXPECT_EQ(failed->source, commands::CommandSource::hook);
    EXPECT_TRUE(startup.blocks(ClientId{91}));
    EXPECT_TRUE(startup.causes().empty());
    EXPECT_EQ(ServerHookEvents::diagnostics(server).records().size(), 1U);
    finish_events(server, *catalogs);
    EXPECT_TRUE(startup.finished());
    EXPECT_FALSE(startup.blocks(ClientId{91}));
    EXPECT_EQ(startup.causes().size(), 1U);
}

/** @brief Reject event overflow after committing the rename and retain bounded failure evidence. */
TEST(HookEvents, QueuePressureDoesNotReversePrimaryEffects) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    auto &queue = ServerCommandQueue::borrow(server);
    for (std::size_t item = 0; item != commands::command_queue_item_limit; ++item)
        ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::io, "occupied"},
                                        commands::CommandSource::submitted));
    constexpr std::size_t changes = hook_diagnostic_count_limit + 3;
    for (std::size_t change = 0; change != changes; ++change)
        ASSERT_TRUE(server.rename_session(session->id, "committed-" + std::to_string(change)));
    EXPECT_EQ(server.sessions().front().name, "committed-" + std::to_string(changes - 1));
    const auto &diagnostics = ServerHookEvents::diagnostics(server);
    EXPECT_LE(diagnostics.records().size(), hook_diagnostic_count_limit);
    EXPECT_GT(diagnostics.discarded(), 0U);
    EXPECT_EQ(diagnostics.records().size() + diagnostics.discarded(), changes);
    ASSERT_FALSE(diagnostics.records().empty());
    EXPECT_EQ(diagnostics.records().front().error.code, TmuxErrorCode::backpressure);
    const auto copied = server.hook_diagnostics();
    EXPECT_EQ(copied.records.size(), diagnostics.records().size());
    EXPECT_EQ(copied.discarded, diagnostics.discarded());
    EXPECT_EQ(std::get<SessionHookSubject>(copied.records.front().subject).name, "committed-0");
    queue.clear();
    ASSERT_TRUE(server.rename_session(session->id, "recovered"));
    const auto recovered = finish_events(server, *catalogs);
    ASSERT_EQ(recovered.size(), 1U);
    EXPECT_TRUE(recovered.front().outcome);
    EXPECT_EQ(std::get<SessionHookSubject>(copied.records.front().subject).name, "committed-0");
}

/** @brief Reject a whole oversized hook fanout before any member produces effects. */
TEST(HookEvents, DeliveryAdmitsAllMembersAtomically) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    std::string body;
    for (unsigned command = 0; command != 150; ++command)
        body += "set-buffer -b partial forbidden ; ";
    const auto member = event_commands(*catalogs, body);
    ASSERT_TRUE((*table)->set_member(session_hooks::renamed.name, 0, member));
    ASSERT_TRUE((*table)->set_member(session_hooks::renamed.name, 1, member));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    const auto completed = finish_events(server, *catalogs);
    ASSERT_EQ(completed.size(), 1U);
    ASSERT_FALSE(completed.front().outcome);
    EXPECT_EQ(completed.front().outcome.error().code, TmuxErrorCode::backpressure);
    EXPECT_FALSE(server.read_paste_buffer("partial"));
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_EQ(ServerHookEvents::diagnostics(server).records().size(), 1U);
}

/** @brief Bound diagnostic bytes without losing earlier evidence or rejecting a later small cause.
 */
TEST(HookEvents, DiagnosticTextRetentionCountsEveryRecord) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    ASSERT_TRUE(server.create_session("captured", "/bin/cat"));
    const auto completed = finish_events(server, *catalogs);
    ASSERT_EQ(completed.size(), 1U);
    ASSERT_TRUE(completed.front().hook);
    HookDiagnostics diagnostics;
    const auto large = std::string(hook_diagnostic_byte_limit / 2, 'x');
    diagnostics.retain(*completed.front().hook, {TmuxErrorCode::io, large});
    diagnostics.retain(*completed.front().hook, {TmuxErrorCode::protocol, large});
    diagnostics.retain(*completed.front().hook, {TmuxErrorCode::not_found, "later small failure"});
    const auto records = diagnostics.records();
    ASSERT_EQ(records.size(), 2U);
    EXPECT_EQ(records.front().error.code, TmuxErrorCode::io);
    EXPECT_EQ(records.back().error.code, TmuxErrorCode::not_found);
    EXPECT_EQ(diagnostics.discarded(), 1U);
}

/** @brief Cancel pending hook ownership and suffix work while preserving the committed rename. */
TEST(HookEvents, CancellationReleasesWaitsWithoutReversingPrimaryEffects) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<AwaitHookSignal>());
    auto waits = std::move(registry).freeze(catalogs->native_operations);
    ASSERT_TRUE(waits);
    const auto wait = commands::CommandList::from_control_text(*waits, "hook-test-wait");
    ASSERT_TRUE(wait);
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *wait));
    ASSERT_TRUE((*table)->set_member(
        session_hooks::renamed.name, 1,
        event_commands(*catalogs, "set-buffer -b cancelled-suffix forbidden")));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    auto &queue = ServerCommandQueue::borrow(server);
    ASSERT_TRUE(queue.waiting());
    queue.clear();
    ASSERT_TRUE(queue.empty());
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_FALSE(server.read_paste_buffer("cancelled-suffix"));
    ASSERT_TRUE(server.signal_wait_channel("hook-release"));
    auto next = server.wait_for_signal("hook-release", std::nullopt);
    ASSERT_TRUE(next);
    const auto remembered = next->poll();
    ASSERT_TRUE(remembered);
    EXPECT_TRUE(*remembered);
}

/** @brief Charge captured facts throughout suspension and release capacity on completion or
 * cancellation. */
TEST(HookEvents, CapturedFactsRemainChargedUntilDescendantsRetire) {
    for (const bool cancel : {false, true}) {
        SCOPED_TRACE(cancel ? "cancel" : "complete");
        auto catalogs = build_server_api_catalogs();
        ASSERT_TRUE(catalogs);
        Server server;
        const auto session = server.create_session(std::string(128, 'a'), "/bin/cat");
        ASSERT_TRUE(session);
        finish_events(server, *catalogs);
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<AwaitHookSignal>());
        auto waits = std::move(registry).freeze(catalogs->native_operations);
        ASSERT_TRUE(waits);
        const auto wait = commands::CommandList::from_control_text(*waits, "hook-test-wait");
        ASSERT_TRUE(wait);
        const auto table =
            ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
        ASSERT_TRUE(table);
        ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *wait));
        ASSERT_TRUE(server.rename_session(session->id, std::string(128, 'b')));
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
        auto &queue = ServerCommandQueue::borrow(server);
        ASSERT_TRUE(queue.waiting());
        // The remaining 32 bytes fit the wait command, but cannot also retain its captured name.
        const std::string message(commands::command_queue_byte_limit - 32, 'x');
        const auto crowded =
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted);
        ASSERT_FALSE(crowded);
        EXPECT_EQ(crowded.error().code, TmuxErrorCode::backpressure);
        if (cancel)
            queue.clear();
        else {
            ASSERT_TRUE(server.signal_wait_channel("hook-release"));
            finish_events(server, *catalogs);
        }
        ASSERT_TRUE(queue.empty());
        ASSERT_TRUE(
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted));
    }
}
/** @brief Capture a shared window through the newest linked session and its preferred membership.
 */
TEST(HookEvents, WindowCaptureUsesLinkedSessionAndMembership) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto linked = server.create_session("linked", "/bin/cat");
    const auto unrelated = server.create_session("unrelated", "/bin/cat");
    ASSERT_TRUE(first && linked && unrelated);
    const auto high = server.link_window(first->window, linked->id, 9);
    const auto low = server.link_window(first->window, linked->id, 2);
    ASSERT_TRUE(high && low);
    finish_events(server, *catalogs);
    const auto table =
        ServerHookTables::for_owner(server, WindowHooks{first->window}, window_hooks::renamed);
    ASSERT_TRUE(table);
    ASSERT_TRUE(
        (*table)->replace(window_hooks::renamed.name,
                          event_commands(*catalogs, "display-message -p '#{session_name}'")));
    ASSERT_TRUE(server.rename_window(first->window, "captured"));
    ASSERT_FALSE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.select_window(high->id));
    const auto first_delivery = finish_events(server, *catalogs);
    ASSERT_TRUE(first_delivery.front().hook);
    const auto &event = *first_delivery.front().hook;
    EXPECT_EQ(std::get<WindowHookSubject>(event.subject).id, first->window);
    EXPECT_EQ(std::get<WindowHookSubject>(event.subject).name, "captured");
    ASSERT_TRUE(event.target);
    EXPECT_EQ(event.target->session, linked->id);
    EXPECT_EQ(event.target->window_link, low->id);
    ASSERT_GT(first_delivery.size(), 1U);
    ASSERT_TRUE(first_delivery[1].outcome);
    EXPECT_EQ(first_delivery[1].outcome->output, "linked\n");
    ASSERT_TRUE(server.rename_window(first->window, "current-membership"));
    const auto current = finish_events(server, *catalogs);
    ASSERT_TRUE(current.front().hook && current.front().hook->target);
    EXPECT_EQ(current.front().hook->target->window_link, high->id);
    ASSERT_TRUE(server.rename_window(first->window, "current-membership"));
    const auto repeated = finish_events(server, *catalogs);
    ASSERT_EQ(repeated.size(), 2U);
    EXPECT_EQ(repeated.front().hook->description.name, "window-renamed");
    EXPECT_FALSE(server.rename_window(first->window, ""));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
}

/** @brief Emit committed session selections through explicit, relative, and unlink mutation paths.
 */
TEST(HookEvents, WindowSelectionIncludesUnlinkAndRelativeOperations) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("selected", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second = server.create_window(session->id, 1, "second", "/bin/cat");
    ASSERT_TRUE(second);
    finish_events(server, *catalogs);
    ASSERT_TRUE(server.select_window(second->id));
    ASSERT_FALSE(ServerCommandQueue::borrow(server).empty());
    const auto selected = finish_events(server, *catalogs);
    ASSERT_EQ(selected.size(), 1U);
    ASSERT_TRUE(selected.front().hook && selected.front().hook->target);
    EXPECT_EQ(selected.front().hook->description.name, "session-window-changed");
    EXPECT_EQ(selected.front().hook->target->window_link, second->id);
    ASSERT_TRUE(server.select_window(second->id));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    EXPECT_FALSE(server.select_window(WindowLinkId{999999}));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.next_window(session->id));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 1U);
    ASSERT_TRUE(server.previous_window(session->id));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 1U);
    ASSERT_TRUE(server.unlink_window(second->id));
    const auto removed = finish_events(server, *catalogs);
    ASSERT_EQ(removed.size(), 1U);
    ASSERT_TRUE(removed.front().hook && removed.front().hook->target);
    EXPECT_EQ(removed.front().hook->target->window_link, session->link);
    ASSERT_TRUE(server.kill_session(session->id));
    const auto closed = finish_events(server, *catalogs);
    ASSERT_EQ(closed.size(), 1U);
    EXPECT_EQ(closed.front().hook->description.name, "session-closed");
}

/** @brief Preserve split and zoom notification order and each captured active-pane target. */
TEST(HookEvents, SplitSelectionAndZoomCaptureOrderedTargets) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("panes", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    auto events = finish_events(server, *catalogs);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].hook->description.name, "window-pane-changed");
    EXPECT_EQ(events[1].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[0].hook->target->pane, second->id);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    events = finish_events(server, *catalogs);
    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].hook->description.name, "window-pane-changed");
    EXPECT_EQ(events[1].hook->description.name, "window-layout-changed");
    ASSERT_TRUE(server.select_pane(second->id, true));
    events = finish_events(server, *catalogs);
    ASSERT_EQ(events.size(), 3U);
    EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[0].hook->target->pane, session->pane);
    EXPECT_EQ(events[1].hook->description.name, "window-pane-changed");
    EXPECT_EQ(events[1].hook->target->pane, second->id);
    EXPECT_EQ(events[2].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[2].hook->target->pane, second->id);
    ASSERT_TRUE(server.select_pane(second->id, true));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    EXPECT_FALSE(server.split_pane(second->id, PaneSplitOrientation::left_right, ""));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    const auto third =
        server.split_pane(second->id, PaneSplitOrientation::top_bottom, "/bin/cat", true);
    ASSERT_TRUE(third);
    events = finish_events(server, *catalogs);
    ASSERT_EQ(events.size(), 4U);
    EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[0].hook->target->pane, second->id);
    EXPECT_EQ(events[1].hook->description.name, "window-pane-changed");
    EXPECT_EQ(events[2].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[3].hook->description.name, "window-layout-changed");
    EXPECT_EQ(events[3].hook->target->pane, third->id);
}

/** @brief Accepted layout assignments notify even without geometry changes; size changes follow
 * layout notifications. */
TEST(HookEvents, LayoutAssignmentAndClientSizeHaveDistinctNotifications) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("layout", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    for (unsigned repeat = 0; repeat != 2; ++repeat) {
        ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
        const auto events = finish_events(server, *catalogs);
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
    }
    ASSERT_TRUE(LatestClientWindowSize::apply(server, session->id, {30, 100}));
    const auto sized = finish_events(server, *catalogs);
    ASSERT_EQ(sized.size(), 2U);
    EXPECT_EQ(sized[0].hook->description.name, "window-layout-changed");
    EXPECT_EQ(sized[1].hook->description.name, "window-resized");
    ASSERT_TRUE(LatestClientWindowSize::apply(server, session->id, {30, 100}));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    EXPECT_FALSE(LatestClientWindowSize::apply(server, session->id, {0, 100}));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    finish_events(server, *catalogs);
    ASSERT_TRUE(LatestClientWindowSize::apply(server, session->id, {32, 110}));
    const auto zoomed_size = finish_events(server, *catalogs);
    ASSERT_EQ(zoomed_size.size(), 4U);
    for (std::size_t index = 0; index != zoomed_size.size(); ++index) {
        ASSERT_TRUE(zoomed_size[index].hook && zoomed_size[index].hook->target);
        EXPECT_EQ(zoomed_size[index].hook->description.name,
                  index == 3 ? "window-resized" : "window-layout-changed");
        EXPECT_EQ(zoomed_size[index].hook->target->pane, session->pane);
    }
    ASSERT_TRUE(LatestClientWindowSize::apply(server, session->id, {32, 110}));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.next_layout(session->window));
    const auto unzoomed = finish_events(server, *catalogs);
    ASSERT_EQ(unzoomed.size(), 3U);
    EXPECT_EQ(unzoomed[0].hook->description.name, "window-layout-changed");
    EXPECT_EQ(unzoomed[1].hook->description.name, "window-layout-changed");
    EXPECT_EQ(unzoomed[2].hook->description.name, "window-layout-changed");
    ASSERT_TRUE(server.previous_layout(session->window));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 2U);
}

/** @brief Capture inactive pane modes through their shared window and notify only real mode
 * transitions. */
TEST(HookEvents, PaneModesCaptureTheirSubjectInsteadOfTheActivePane) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("copy", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto linked = server.create_session("linked", "/bin/cat");
    ASSERT_TRUE(linked);
    const auto membership = server.link_window(session->window, linked->id, 3);
    ASSERT_TRUE(membership);
    finish_events(server, *catalogs);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto entered = finish_events(server, *catalogs);
    ASSERT_EQ(entered.size(), 1U);
    ASSERT_TRUE(entered[0].hook && entered[0].hook->target);
    const auto &event = *entered[0].hook;
    EXPECT_EQ(event.description.name, "pane-mode-changed");
    EXPECT_EQ(std::get<PaneHookSubject>(event.subject).id, session->pane);
    EXPECT_EQ(std::get<PaneHookSubject>(event.subject).window.id, session->window);
    EXPECT_EQ(event.target->pane, session->pane);
    EXPECT_EQ(event.target->window_link, membership->id);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    ASSERT_TRUE(server.copy_selection(session->pane, CopySelectionDisposition::keep_selection));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.copy_selection(session->pane, CopySelectionDisposition::cancel_mode));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 1U);
    ASSERT_TRUE(server.cancel_copy_mode(session->pane));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.cancel_copy_mode(session->pane));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 2U);
    EXPECT_FALSE(server.enter_copy_mode(PaneId{999999}));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
}

/** @brief Retiring the final window membership reports an active mode through a surviving hook
 * owner while preserving the removed pane's facts. */
TEST(HookEvents, PaneRetirementSelectsSurvivingModeHookOwner) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const bool remove_session : {false, true}) {
        for (const bool active_mode : {false, true}) {
            SCOPED_TRACE(remove_session);
            SCOPED_TRACE(active_mode);
            Server server;
            const auto removed = server.create_session("removed", "/bin/cat");
            ASSERT_TRUE(removed);
            ASSERT_TRUE(server.rename_window(removed->window, "removed-window"));
            if (!remove_session) {
                ASSERT_TRUE(server.create_window(removed->id, 1, "retained", "/bin/cat"));
                ASSERT_TRUE(server.select_window(removed->link));
            }
            const auto survivor = server.create_session("survivor", "/bin/cat");
            ASSERT_TRUE(survivor);
            if (active_mode)
                ASSERT_TRUE(server.enter_copy_mode(removed->pane));
            finish_events(server, *catalogs);
            const auto table =
                ServerHookTables::for_owner(server, GlobalWindowHooks{}, pane_hooks::mode_changed);
            ASSERT_TRUE(table);
            ASSERT_TRUE((*table)->replace(
                pane_hooks::mode_changed.name,
                event_commands(*catalogs, "display-message -p '#{hook}|#{hook_pane}|#{hook_window}|"
                                          "#{hook_window_name}|#{hook_session}|#{session_name}'")));

            ASSERT_TRUE(remove_session ? server.kill_session(removed->id)
                                       : server.unlink_window(removed->link));
            EXPECT_FALSE(server.pane_status(removed->pane));
            EXPECT_FALSE(server.window(removed->window));
            const auto events = finish_events(server, *catalogs);
            ASSERT_EQ(events.size(), active_mode ? 3U : 1U);
            ASSERT_TRUE(events.back().hook);
            EXPECT_EQ(events.back().hook->description.name,
                      remove_session ? "session-closed" : "session-window-changed");
            if (active_mode) {
                ASSERT_TRUE(events.front().hook);
                EXPECT_EQ(events.front().hook->description.name, "pane-mode-changed");
                const auto &subject = std::get<PaneHookSubject>(events.front().hook->subject);
                EXPECT_EQ(subject.id, removed->pane);
                EXPECT_EQ(subject.window.id, removed->window);
                EXPECT_EQ(subject.window.name, "removed-window");
                ASSERT_TRUE(events[1].outcome);
                EXPECT_EQ(events[1].outcome->output,
                          "pane-mode-changed|%" + std::to_string(removed->pane.value) + "|@" +
                              std::to_string(removed->window.value) +
                              "|removed-window||survivor\n");
            }
        }
    }
}

/** @brief Notify each requested resize axis with a border, including clamped or unchanged sizes. */
TEST(HookEvents, ResizeNotificationsFollowExistingBordersAndUnzoom) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("borders", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    ASSERT_TRUE(server.resize_pane(session->pane, PaneResizeDirection::left, 1));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    finish_events(server, *catalogs);
    for (unsigned repeat = 0; repeat != 2; ++repeat) {
        ASSERT_TRUE(server.resize_pane(session->pane, PaneResizeDirection::left, 1000));
        const auto events = finish_events(server, *catalogs);
        ASSERT_EQ(events.size(), 1U);
        EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
    }
    ASSERT_TRUE(server.resize_pane_to(session->pane, 1, std::nullopt));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 1U);
    ASSERT_TRUE(server.resize_pane_to(session->pane, std::nullopt, 24));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.resize_pane_to(session->pane, 20, 20));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 1U);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::top_bottom, "/bin/cat"));
    finish_events(server, *catalogs);
    ASSERT_TRUE(server.resize_pane_to(session->pane, 25, 5));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 2U);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    finish_events(server, *catalogs);
    EXPECT_FALSE(server.resize_pane_to(session->pane, 0, 5));
    ASSERT_TRUE(server.resize_pane(session->pane, PaneResizeDirection::left, 0));
    EXPECT_TRUE(ServerCommandQueue::borrow(server).empty());
    ASSERT_TRUE(server.resize_pane_to(session->pane, 25, 5));
    EXPECT_EQ(finish_events(server, *catalogs).size(), 3U);
}
} // namespace tmux_cxx
