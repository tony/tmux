#include "commands/command_list.hpp"
#include "commands/command_registry.hpp"
#include "configuration/server_startup_configuration.hpp"
#include "hook/server_hook_events.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"
#include "session/session_hooks.hpp"

#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <stdexcept>

namespace tmux_cxx {
namespace {
/** @brief Exercise real native wait ownership without changing stock wait-for's client rule. */
struct AwaitHookSignal {
    using Request = std::monostate; ///< Fixed fixture channel requires no parsed arguments.
    static constexpr std::array operations{
        WaitForSignal::description.id}; ///< Native wait contract.
    static constexpr commands::CommandDescription description{.name = "hook-test-wait",
                                                              .syntax = "hook-test-wait",
                                                              .aliases = {},
                                                              .operations = operations};
    ///< Test-only adapter retained through ordinary command definitions.
    /** @brief Reject arguments before preparing the fixed native-wait fixture. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "no arguments expected"});
        return Request{};
    }
    /** @brief Retain an actual wait registration until another operation signals its channel. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request) {
        auto wait = WaitForSignal::execute(invocation.server, {"hook-release", std::nullopt});
        if (!wait)
            return std::unexpected(wait.error());
        /** @brief Poll the owned native registration without repeating its initial operation. */
        auto resume = [wait = std::move(*wait)](commands::CommandInvocation &) mutable
            -> Result<std::optional<commands::CommandOutcome>> {
            const auto ready = wait.poll();
            if (!ready)
                return std::unexpected(ready.error());
            if (*ready)
                return std::optional{
                    commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
            return std::optional<commands::CommandOutcome>{};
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
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
    const auto removed = ServerHookTables::for_owner(server, original->id, session_hooks::closed);
    const auto living = ServerHookTables::for_owner(server, survivor->id, session_hooks::closed);
    ASSERT_TRUE(removed && living);
    ASSERT_TRUE((*removed)->replace(session_hooks::closed.name,
                                    event_commands(*catalogs, "set-buffer -b closed removed")));
    ASSERT_TRUE((*living)->replace(session_hooks::closed.name,
                                   event_commands(*catalogs, "set-buffer -b closed survivor")));
    ASSERT_TRUE(server.kill_session(original->id));
    const auto later = server.create_session("later", "/bin/cat");
    ASSERT_TRUE(later);
    const auto later_table = ServerHookTables::for_owner(server, later->id, session_hooks::closed);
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
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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

/** @brief Select surviving local assignments while retaining a removed session's captured facts. */
TEST(HookEvents, StaleCandidateFallsBackWithoutReplacingCapturedFacts) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto original = server.create_session("original", "/bin/cat");
    const auto survivor = server.create_session("survivor", "/bin/cat");
    ASSERT_TRUE(original && survivor);
    finish_events(server, *catalogs);
    const auto table = ServerHookTables::for_owner(server, survivor->id, session_hooks::renamed);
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
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
    EXPECT_EQ(std::get<SessionHookSubject>(diagnostics.front().event.subject).name, "committed");
}

/** @brief A completed failing hook cannot release startup's barrier or populate startup causes. */
TEST(HookEvents, CompletionAndDiagnosticsRemainSeparateFromStartup) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
    queue.clear();
    ASSERT_TRUE(server.rename_session(session->id, "recovered"));
    const auto recovered = finish_events(server, *catalogs);
    ASSERT_EQ(recovered.size(), 1U);
    EXPECT_TRUE(recovered.front().outcome);
}

/** @brief Reject a whole oversized hook fanout before any member produces effects. */
TEST(HookEvents, DeliveryAdmitsAllMembersAtomically) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    finish_events(server, *catalogs);
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
    const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
        const auto table = ServerHookTables::for_owner(server, session->id, session_hooks::renamed);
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
} // namespace tmux_cxx
