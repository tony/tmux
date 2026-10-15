#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "protocol/native/operation_registry.hpp"

#include <tmux_cxx/paste_buffer/operations/set_paste_buffer.hpp>
#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <memory>

namespace tmux_cxx {
namespace {
/** @brief Exercise prepared request ownership through actual server buffer mutations. */
struct WriteProbeCommand {
    /** @brief Own the buffer identity and bytes independently of parser input. */
    struct Request {
        std::string name;  ///< Buffer to mutate when this command fires.
        std::string bytes; ///< Owned bytes copied during command preparation.
    };
    static inline unsigned reads = 0; ///< Number of typed preparations in the current test.
    static constexpr std::array aliases{std::string_view{"pw"}}; ///< Alias sharing preparation.
    static constexpr std::array operations{SetPasteBuffer::description.id}; ///< Actual dependency.
    static constexpr commands::CommandDescription description{"probe-write", aliases, operations};
    ///< Test command using the existing paste-buffer operation.
    /** @brief Parse exactly one owned buffer name and payload before execution. */
    static Result<Request> read(std::span<const std::string> arguments) {
        ++reads;
        if (arguments.size() != 2)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "two arguments required"});
        return Request{arguments[0], arguments[1]};
    }
    /** @brief Mutate the real buffer store once and return its submitted bytes. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request) {
        const auto stored = invocation.server.set_paste_buffer(request.name, request.bytes);
        if (!stored)
            return std::unexpected(stored.error());
        return commands::CommandOutcome{std::move(request.bytes),
                                        commands::ClientContinuation::unchanged};
    }
};

/** @brief Provide an execution-time failure after successful whole-list preparation. */
struct FailProbeCommand {
    using Request = std::monostate; ///< No arguments are retained by this failing command.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spelling.
    static constexpr std::array operations{
        SetPasteBuffer::description.id}; ///< Shared test catalog.
    static constexpr commands::CommandDescription description{"probe-fail", aliases, operations};
    ///< Failure used to verify group-local removal.
    /** @brief Validate the empty argument list independently of later execution failure. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "no arguments required"});
        return Request{};
    }
    /** @brief Return a recoverable failure without changing persistent server state. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &, Request) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "execution rejected"});
    }
};

/** @brief Observe execution context through an actual server-owned paste buffer. */
struct ObserveContextCommand {
    /** @brief Own the buffer receiving the current invoking-client identity. */
    struct Request {
        std::string buffer; ///< Buffer mutated when this command executes.
    };
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spelling.
    static constexpr std::array operations{SetPasteBuffer::description.id}; ///< Real mutation.
    static constexpr commands::CommandDescription description{"probe-context", aliases, operations};
    ///< Observer registered through the normal typed catalog.
    /** @brief Parse one owned buffer name without observing invocation state. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (arguments.size() != 1)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "one buffer required"});
        return Request{arguments[0]};
    }
    /** @brief Store the admission's client identity, or a clientless marker. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request) {
        const auto value =
            invocation.context.client ? std::to_string(invocation.context.client->value) : "server";
        const auto stored = invocation.server.set_paste_buffer(request.buffer, value);
        if (!stored)
            return std::unexpected(stored.error());
        return commands::CommandOutcome{value, commands::ClientContinuation::unchanged};
    }
};

/** @brief Own the readiness and retirement facts of one test-controlled suspension. */
struct AwaitState {
    bool ready = false;       ///< Test-owned event that permits continuation completion.
    unsigned executions = 0;  ///< Initial command invocations, excluding resumes.
    unsigned resumes = 0;     ///< Continuation invocations across readiness turns.
    unsigned retirements = 0; ///< Destroyed continuation-owned leases.
    std::optional<commands::CommandClock::time_point> deadline; ///< Borrowed scheduling fact.
    std::optional<TmuxError> failure;     ///< Recoverable error delivered at test readiness.
    std::optional<ClientId> fired_client; ///< Invoking identity observed during initial execution.
    std::optional<ClientId> resumed_client; ///< Invoking identity observed during continuation.
};
/** @brief Prove queue cancellation destroys the continuation's owned resources. */
struct AwaitLease {
    /** @brief Share test readiness while retaining a distinct continuation lifetime. */
    explicit AwaitLease(std::shared_ptr<AwaitState> owner) : state(std::move(owner)) {}
    /** @brief Record retirement after completion or explicit queue cancellation. */
    ~AwaitLease() { ++state->retirements; }
    std::shared_ptr<AwaitState> state; ///< Readiness owner retained by this lease.
};
/** @brief Return a move-owned pending command without introducing stock waiting semantics. */
struct AwaitProbeCommand {
    using Request = std::shared_ptr<AwaitState>; ///< Owned test readiness supplied before parsing.
    static inline Request current;               ///< Readiness selected by the current test.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spelling.
    static constexpr std::array operations{
        SetPasteBuffer::description.id}; ///< Shared test catalog.
    static constexpr commands::CommandDescription description{"probe-wait", aliases, operations};
    ///< Test-only pending command with an owned continuation.
    /** @brief Capture the current readiness owner during the single preparation call. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty() || !current)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "owned readiness required"});
        return current;
    }
    /** @brief Fire once and retain a distinct lease until readiness or queue cancellation. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request) {
        ++request->executions;
        request->fired_client = invocation.context.client;
        const auto deadline = request->deadline;
        auto lease = std::make_unique<AwaitLease>(std::move(request));
        /** @brief Resume only this test-owned suspension without invoking its command again. */
        auto resume = [lease = std::move(lease)](commands::CommandInvocation &invocation)
            -> Result<std::optional<commands::CommandOutcome>> {
            ++lease->state->resumes;
            lease->state->resumed_client = invocation.context.client;
            if (!lease->state->ready)
                return std::optional<commands::CommandOutcome>{};
            if (lease->state->failure)
                return std::unexpected(*lease->state->failure);
            return std::optional{
                commands::CommandOutcome{"released", commands::ClientContinuation::unchanged}};
        };
        return commands::CommandReply{commands::PendingCommand{deadline, std::move(resume)}};
    }
};

/** @brief Freeze typed test adapters against the concrete buffer operation they require. */
Result<commands::CommandCatalog> probe_catalog() {
    protocol::native::OperationRegistry operations;
    if (const auto added = operations.add<SetPasteBuffer>(); !added)
        return std::unexpected(added.error());
    const auto operation_catalog = std::move(operations).freeze();
    if (!operation_catalog)
        return std::unexpected(operation_catalog.error());
    commands::CommandRegistry registry;
    if (const auto added = registry.add<WriteProbeCommand>(); !added)
        return std::unexpected(added.error());
    if (const auto added = registry.add<FailProbeCommand>(); !added)
        return std::unexpected(added.error());
    if (const auto added = registry.add<AwaitProbeCommand>(); !added)
        return std::unexpected(added.error());
    if (const auto added = registry.add<ObserveContextCommand>(); !added)
        return std::unexpected(added.error());
    return std::move(registry).freeze(*operation_catalog);
}
} // namespace

/** @brief Prepare every typed request before effects and retain quoted separators after input
 * destruction. */
TEST(CommandQueue, PreparationOwnsRequestsAndRejectsWholeMalformedGroups) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    Server server;
    WriteProbeCommand::reads = 0;
    std::string input = R"(pw kept ';'; probe-write other escaped\;)";
    auto list = commands::CommandList::from_control_text(*catalog, input);
    ASSERT_TRUE(list);
    EXPECT_EQ(list->size(), 2U);
    EXPECT_EQ(WriteProbeCommand::reads, 2U);
    input.clear();
    EXPECT_FALSE(server.read_paste_buffer("kept"));
    EXPECT_FALSE(
        commands::CommandList::from_control_text(*catalog, "probe-write never one; unknown"));
    EXPECT_FALSE(commands::CommandList::from_control_text(
        *catalog, "probe-write never one; probe-write 'unfinished"));
    EXPECT_FALSE(commands::CommandList::from_control_text(
        *catalog, "probe-write never one; probe-write broken"));
    EXPECT_FALSE(server.read_paste_buffer("never"));
    const auto preparations = WriteProbeCommand::reads;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::startup));
    const auto first = queue.advance_one(server);
    ASSERT_TRUE(first && first->outcome);
    EXPECT_EQ(first->source, commands::CommandSource::startup);
    EXPECT_EQ(first->kind, commands::CommandQueueEventKind::fired);
    EXPECT_FALSE(first->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("kept"), ";");
    const auto second = queue.advance_one(server);
    ASSERT_TRUE(second && second->outcome);
    EXPECT_TRUE(second->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("other"), "escaped;");
    EXPECT_EQ(WriteProbeCommand::reads, preparations);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(queue.advance_one(server));
}

/** @brief Reuse parsed definitions after execution and cancellation without consuming their typed
 * requests. */
TEST(CommandQueue, DefinitionsSurviveExecutionAndCancellation) {
    WriteProbeCommand::reads = 0;
    std::optional<commands::CommandList> list;
    {
        const auto catalog = probe_catalog();
        ASSERT_TRUE(catalog);
        const std::string input = "pw retained payload";
        auto parsed = commands::CommandList::from_control_text(*catalog, input);
        ASSERT_TRUE(parsed);
        list = std::move(*parsed);
    }
    EXPECT_EQ(WriteProbeCommand::reads, 1U);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    ASSERT_EQ(list->size(), 1U);
    const auto first = queue.advance_one(server);
    ASSERT_TRUE(first && first->outcome);
    EXPECT_EQ(first->outcome->output, "payload");
    EXPECT_EQ(*server.read_paste_buffer("retained"), "payload");
    const auto retained = *list;
    list.reset();
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    queue.clear();
    ASSERT_EQ(retained.size(), 1U);
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    const auto repeated = queue.advance_one(server);
    ASSERT_TRUE(repeated && repeated->outcome);
    EXPECT_EQ(repeated->outcome->output, "payload");
    EXPECT_EQ(*server.read_paste_buffer("retained"), "payload");
    EXPECT_EQ(WriteProbeCommand::reads, 1U);
    EXPECT_TRUE(queue.empty());
}

/** @brief Distinguish packed trailing separators from escaped literal semicolons. */
TEST(CommandQueue, PackedArgumentsKeepTheirOwnSeparatorGrammar) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const std::vector<std::string> leading{";", "probe-write", "unexpected", "value"};
    EXPECT_FALSE(commands::CommandList::from_arguments(*catalog, leading));
    const std::vector<std::string> consecutive{"probe-write", "unexpected",  "value", ";",
                                               ";",           "probe-write", "later", "value"};
    EXPECT_FALSE(commands::CommandList::from_arguments(*catalog, consecutive));
    EXPECT_FALSE(
        commands::CommandList::from_control_text(*catalog, "; probe-write unexpected value"));
    const std::vector<std::string> trailing{"probe-write", "trailing", "value", ";"};
    auto trailing_list = commands::CommandList::from_arguments(*catalog, trailing);
    ASSERT_TRUE(trailing_list);
    EXPECT_EQ(trailing_list->size(), 1U);
    auto text_separators =
        commands::CommandList::from_control_text(*catalog, "probe-write control value;;;");
    ASSERT_TRUE(text_separators);
    EXPECT_EQ(text_separators->size(), 1U);
    auto comment = commands::CommandList::from_control_text(
        *catalog, "probe-write comment value # ; probe-write skipped value");
    EXPECT_TRUE(comment);
    if (comment)
        EXPECT_EQ(comment->size(), 1U);
    auto literal_hash = commands::CommandList::from_control_text(
        *catalog, "probe-write quoted '#'; probe-write escaped \\#");
    ASSERT_TRUE(literal_hash);
    EXPECT_EQ(literal_hash->size(), 2U);
    commands::CommandQueue no_op_queue;
    for (const auto text : {" \t", "# comment"}) {
        auto no_op = commands::CommandList::from_control_text(*catalog, text);
        EXPECT_TRUE(no_op);
        if (no_op) {
            EXPECT_EQ(no_op->size(), 0U);
            EXPECT_TRUE(no_op_queue.enqueue(*no_op, {}, commands::CommandSource::submitted));
        }
        EXPECT_TRUE(no_op_queue.empty());
        EXPECT_FALSE(no_op_queue.has_runnable_work());
    }
    const std::vector<std::string> arguments{"probe-write", "tail",    "one;",
                                             "probe-write", "literal", "two\\;"};
    auto list = commands::CommandList::from_arguments(*catalog, arguments);
    ASSERT_TRUE(list);
    ASSERT_EQ(list->size(), 2U);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::startup));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("tail"), "one");
    EXPECT_EQ(*server.read_paste_buffer("literal"), "two;");
}

/** @brief Suspend only one FIFO, retain deadlines, and resume without repeating effects. */
TEST(CommandQueue, WaitingPreservesOtherQueuesAndFiresOnce) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto state = std::make_shared<AwaitState>();
    state->deadline = commands::CommandClock::now() + std::chrono::milliseconds(500);
    AwaitProbeCommand::current = state;
    auto held =
        commands::CommandList::from_control_text(*catalog, "probe-wait; probe-write suffix done");
    auto independent =
        commands::CommandList::from_control_text(*catalog, "probe-write sibling open");
    ASSERT_TRUE(held && independent);
    Server server;
    commands::CommandQueue queue;
    commands::CommandQueue sibling;
    ASSERT_TRUE(queue.enqueue(*held, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(sibling.enqueue(*independent, {}, commands::CommandSource::submitted));
    const auto started = queue.advance_one(server);
    ASSERT_TRUE(started && started->outcome);
    EXPECT_EQ(started->kind, commands::CommandQueueEventKind::fired);
    EXPECT_TRUE(started->outcome->output.empty());
    EXPECT_FALSE(started->list_finished);
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.has_runnable_work());
    EXPECT_EQ(queue.next_deadline(), state->deadline);
    EXPECT_FALSE(queue.advance_one(server));
    ASSERT_TRUE(sibling.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("sibling"), "open");
    EXPECT_FALSE(server.read_paste_buffer("suffix"));
    state->ready = true;
    const auto resumed = queue.advance_one(server);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_EQ(resumed->kind, commands::CommandQueueEventKind::resumed);
    EXPECT_FALSE(resumed->list_finished);
    EXPECT_EQ(resumed->outcome->output, "released");
    EXPECT_EQ(state->executions, 1U);
    EXPECT_EQ(state->retirements, 1U);
    EXPECT_FALSE(queue.waiting());
    EXPECT_TRUE(queue.has_runnable_work());
    EXPECT_FALSE(queue.next_deadline());
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("suffix"), "done");
    EXPECT_TRUE(queue.empty());
}

/** @brief Preserve earlier effects while errors remove only their own group and retain ordered
 * parse failures. */
TEST(CommandQueue, ErrorsDropOneGroupAndPreserveLaterSubmissions) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    auto failed = commands::CommandList::from_control_text(
        *catalog, "probe-write prefix kept; probe-fail; probe-write skipped never");
    auto later = commands::CommandList::from_control_text(*catalog, "probe-write later kept");
    ASSERT_TRUE(failed && later);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*failed, {}, commands::CommandSource::startup));
    ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::invalid_argument, "parse rejected"},
                                    commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    const auto failed_event = queue.advance_one(server);
    ASSERT_TRUE(failed_event && !failed_event->outcome);
    EXPECT_EQ(failed_event->outcome.error().operation, "probe-fail");
    EXPECT_TRUE(failed_event->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("prefix"), "kept");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    const auto parse_error = queue.advance_one(server);
    ASSERT_TRUE(parse_error && !parse_error->outcome);
    EXPECT_EQ(parse_error->source, commands::CommandSource::submitted);
    EXPECT_EQ(parse_error->outcome.error().message, "parse rejected");
    EXPECT_TRUE(parse_error->list_finished);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("later"), "kept");
    EXPECT_TRUE(queue.empty());
}

/** @brief Failure removes later uses of the same stored group while preserving unrelated work and
 * other queues. */
TEST(CommandQueue, StoredFailureGroupsRemoveLaterUses) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto stored = commands::CommandList::from_control_text(
        *catalog, "probe-write prefix kept; probe-fail; probe-write skipped never");
    const auto later = commands::CommandList::from_control_text(*catalog, "probe-write later kept");
    const auto separately_parsed = commands::CommandList::from_control_text(
        *catalog, "probe-write prefix kept; probe-fail; probe-write skipped never");
    ASSERT_TRUE(stored && later && separately_parsed);
    const auto retained = *stored;
    Server server;
    commands::CommandQueue queue;
    commands::CommandQueue sibling;
    ASSERT_TRUE(queue.enqueue(*stored, {}, commands::CommandSource::startup));
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::invalid_argument, "separate parse error"},
                                    commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(*separately_parsed, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(sibling.enqueue(retained, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    const auto failed = queue.advance_one(server);
    ASSERT_TRUE(failed && !failed->outcome);
    EXPECT_TRUE(failed->list_finished);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("later"), "kept");
    const auto parse_error = queue.advance_one(server);
    ASSERT_TRUE(parse_error);
    ASSERT_FALSE(parse_error->outcome);
    EXPECT_EQ(parse_error->outcome.error().message, "separate parse error");
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    const auto separate_failure = queue.advance_one(server);
    ASSERT_TRUE(separate_failure && !separate_failure->outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    ASSERT_TRUE(sibling.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("prefix"), "kept");
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
}

/** @brief Cancel one repeated suspension independently and retain unrelated work after another
 * execution's resume failure. */
TEST(CommandQueue, RepeatedSuspensionsOwnTheirFailureAndCancellation) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto state = std::make_shared<AwaitState>();
    AwaitProbeCommand::current = state;
    const auto held =
        commands::CommandList::from_control_text(*catalog, "probe-wait; probe-write skipped never");
    const auto later = commands::CommandList::from_control_text(*catalog, "probe-write later kept");
    ASSERT_TRUE(held && later);
    Server server;
    commands::CommandQueue queue;
    commands::CommandQueue sibling;
    ASSERT_TRUE(queue.enqueue(*held, {}, commands::CommandSource::startup));
    ASSERT_TRUE(queue.enqueue(*held, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::invalid_argument, "retained diagnostic"},
                                    commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(sibling.enqueue(*held, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    ASSERT_TRUE(sibling.advance_one(server)->outcome);
    sibling.clear();
    EXPECT_EQ(state->retirements, 1U);
    EXPECT_TRUE(queue.waiting());
    state->failure = TmuxError{TmuxErrorCode::invalid_argument, "continuation rejected"};
    state->ready = true;
    const auto failed = queue.advance_one(server);
    ASSERT_TRUE(failed && !failed->outcome);
    EXPECT_EQ(failed->kind, commands::CommandQueueEventKind::resumed);
    EXPECT_EQ(failed->outcome.error().operation, "probe-wait");
    EXPECT_EQ(state->retirements, 2U);
    EXPECT_EQ(state->executions, 2U);
    EXPECT_EQ(state->resumes, 1U);
    EXPECT_FALSE(queue.waiting());
    const auto diagnostic = queue.advance_one(server);
    ASSERT_TRUE(diagnostic && !diagnostic->outcome);
    EXPECT_EQ(diagnostic->outcome.error().message, "retained diagnostic");
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("later"), "kept");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_TRUE(queue.empty());
    EXPECT_TRUE(sibling.empty());
}

/** @brief Retain independent admitted contexts across initial execution, suspension, and suffixes.
 */
TEST(CommandQueue, AdmittedContextsSurviveCallerChangesAndSuspension) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    Server server;
    const auto first = StockClientLifecycle::accept(server);
    const auto second = StockClientLifecycle::accept(server);
    ASSERT_TRUE(first && second);
    const auto state = std::make_shared<AwaitState>();
    AwaitProbeCommand::current = state;
    const auto held =
        commands::CommandList::from_control_text(*catalog, "probe-wait; probe-context admission");
    ASSERT_TRUE(held);
    commands::CommandQueue queue;
    commands::CommandContext source{*first};
    ASSERT_TRUE(queue.enqueue(*held, source, commands::CommandSource::submitted));
    source.client = *second;
    ASSERT_TRUE(queue.enqueue(*held, source, commands::CommandSource::submitted));
    source.client.reset();
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    ASSERT_EQ(state->fired_client, *first);
    EXPECT_FALSE(queue.advance_one(server));
    EXPECT_EQ(state->resumed_client, *first);
    state->ready = true;
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("admission"), std::to_string(first->value));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(state->fired_client, *second);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(state->resumed_client, *second);
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    EXPECT_EQ(*server.read_paste_buffer("admission"), std::to_string(second->value));
    EXPECT_EQ(state->executions, 2U);
    EXPECT_EQ(state->retirements, 2U);
    EXPECT_TRUE(queue.empty());
}

/** @brief Queue cancellation retires pending ownership and bounded admission rejects before
 * effects. */
TEST(CommandQueue, CancellationAndAdmissionPreserveEffects) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto state = std::make_shared<AwaitState>();
    AwaitProbeCommand::current = state;
    auto held =
        commands::CommandList::from_control_text(*catalog, "probe-wait; probe-write skipped never");
    ASSERT_TRUE(held);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*held, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server)->outcome);
    queue.clear();
    EXPECT_EQ(state->retirements, 1U);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    for (unsigned index = 0; index < 256; ++index) {
        auto list = commands::CommandList::from_control_text(*catalog, "probe-write never value");
        ASSERT_TRUE(list);
        ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    }
    auto excess = commands::CommandList::from_control_text(*catalog, "probe-write never overflow");
    ASSERT_TRUE(excess);
    const auto rejected = queue.enqueue(*excess, {}, commands::CommandSource::submitted);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    EXPECT_FALSE(server.read_paste_buffer("never"));
    queue.clear();
    const std::vector<std::string> large{"probe-write", "never", std::string(64000, 'x')};
    for (unsigned index = 0; index < 4; ++index) {
        auto list = commands::CommandList::from_arguments(*catalog, large);
        ASSERT_TRUE(list);
        ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    }
    auto oversized = commands::CommandList::from_arguments(*catalog, large);
    ASSERT_TRUE(oversized);
    EXPECT_FALSE(queue.enqueue(*oversized, {}, commands::CommandSource::submitted));
    EXPECT_FALSE(server.read_paste_buffer("never"));
    EXPECT_FALSE(
        commands::CommandList::from_arguments(*catalog, std::vector<std::string>(1001, "x")));
    EXPECT_FALSE(commands::CommandList::from_control_text(*catalog, std::string(65537, 'x')));
}
} // namespace tmux_cxx
