#include "client/operations/display_message_command.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/has_session_command.hpp"
#include "window_link/operations/select_window_command.hpp"

#include <tmux_cxx/paste_buffer/operations/set_paste_buffer.hpp>
#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <utility>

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
    static constexpr commands::CommandDescription description{
        "probe-write", "probe-write buffer data", aliases, operations};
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
    static constexpr commands::CommandDescription description{"probe-fail", "probe-fail", aliases,
                                                              operations};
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
    static constexpr commands::CommandDescription description{
        "probe-context", "probe-context buffer", aliases, operations};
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
    static constexpr commands::CommandDescription description{"probe-wait", "probe-wait", aliases,
                                                              operations};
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

/** @brief Retain independently prepared child definitions and observable insertion outcomes. */
struct InsertionState {
    std::vector<commands::CommandList> children; ///< Batches requested during one execution turn.
    std::vector<configuration::SourceFileDiagnostic>
        source_file_causes; ///< Independent deferred causes admitted after children.
    std::vector<std::optional<TmuxErrorCode>>
        admissions; ///< Success or bounded rejection per batch.
    std::shared_ptr<AwaitState>
        wait; ///< Optional existing test-owned readiness and resource lease.
    std::optional<commands::CommandContext> replacement; ///< Explicit child-local context change.
    std::optional<commands::CommandInvocation>
        saved_invocation;                                  ///< Invalid-borrow rejection probe.
    std::optional<commands::CommandCompletion> completion; ///< Observed root when requested.
    bool observe_completion = false;  ///< Retain the executing root without retaining its queue.
    bool share_child_context = false; ///< Admit all members together with one mutable context.
    bool save_invocation = false;  ///< Capture a copy solely to test insertion between queue turns.
    bool insert_on_resume = false; ///< Delay insertion until a ready continuation receives context.
    bool insert_while_waiting = false;  ///< Accept a batch during an incomplete readiness turn.
    bool fail_after_insertion = false;  ///< Reject the parent after accepting independent children.
    bool throw_after_insertion = false; ///< Escape execution after accepting independent children.
};

/** @brief Exercise real queue insertion through the normal registered command entry point. */
struct InsertProbeCommand {
    /** @brief Own the invocation label and its captured child definitions. */
    struct Request {
        std::string label; ///< Actual paste-buffer identity written before inserting children.
        std::shared_ptr<InsertionState> state; ///< Test-controlled definitions retained by value.
    };
    static inline std::shared_ptr<InsertionState> current; ///< State captured during parsing only.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spelling.
    static constexpr std::array operations{SetPasteBuffer::description.id}; ///< Real mutation.
    static constexpr commands::CommandDescription description{"probe-insert", "probe-insert label",
                                                              aliases, operations};
    ///< Test adapter invoking the production insertion boundary.
    /** @brief Capture one label and the currently selected immutable request owner. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (arguments.size() != 1 || !current)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "label and insertion owner required"});
        return Request{arguments.front(), current};
    }
    /** @brief Request each child batch in order while allowing the parent to handle rejection. */
    static void insert_children(commands::CommandInvocation &invocation, InsertionState &state) {
        if (state.share_child_context) {
            const auto inserted = invocation.insert(state.children, invocation.context);
            state.admissions.push_back(inserted ? std::nullopt
                                                : std::optional{inserted.error().code});
        } else {
            for (const auto &child : state.children) {
                const auto inserted = invocation.insert(child, invocation.context);
                state.admissions.push_back(inserted ? std::nullopt
                                                    : std::optional{inserted.error().code});
            }
        }
        if (!state.source_file_causes.empty()) {
            const auto inserted =
                invocation.insert_source_file_diagnostics(state.source_file_causes);
            state.admissions.push_back(inserted ? std::nullopt
                                                : std::optional{inserted.error().code});
        }
    }
    /** @brief Commit one real mutation, then insert, fail, or retain the existing readiness lease.
     */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request) {
        auto &state = *request.state;
        if (state.observe_completion) {
            auto completion = invocation.completion();
            if (!completion)
                return std::unexpected(completion.error());
            state.completion = std::move(*completion);
        }
        if (state.save_invocation)
            state.saved_invocation.emplace(invocation);
        const auto stored = invocation.server.set_paste_buffer(request.label, request.label);
        if (!stored)
            return std::unexpected(stored.error());
        if (state.replacement)
            invocation.context = *state.replacement;
        if (!state.insert_on_resume)
            insert_children(invocation, state);
        if (state.throw_after_insertion)
            throw std::runtime_error("execution escaped after insertion");
        if (state.fail_after_insertion)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "parent rejected after insertion"});
        if (!state.wait)
            return commands::CommandOutcome{std::move(request.label),
                                            commands::ClientContinuation::unchanged};
        auto held = AwaitProbeCommand::execute(invocation, state.wait);
        if (!held)
            return std::unexpected(held.error());
        auto pending = std::move(std::get<commands::PendingCommand>(*held));
        /** @brief Insert ready children using the resumed invocation rather than a retained borrow.
         */
        auto resume = [state = std::move(request.state), resume = std::move(pending.resume)](
                          commands::CommandInvocation &invocation) mutable
            -> Result<std::optional<commands::CommandOutcome>> {
            if (state->insert_on_resume && (state->wait->ready || state->insert_while_waiting))
                insert_children(invocation, *state);
            return resume(invocation);
        };
        return commands::PendingCommand{pending.deadline, std::move(resume)};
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
    if (const auto added = registry.add<InsertProbeCommand>(); !added)
        return std::unexpected(added.error());
    return std::move(registry).freeze(*operation_catalog);
}
/** @brief Require one queued event while keeping unexpected absence a fatal test failure.
 * @throws std::runtime_error when the queue produces no event. */
commands::CommandQueueEvent next_command_event(commands::CommandQueue &queue, Server &server) {
    auto event = queue.advance_one(server);
    if (!event)
        throw std::runtime_error("command queue did not produce the required event");
    return std::move(*event);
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
    const auto first = next_command_event(queue, server);
    ASSERT_TRUE(first.outcome);
    EXPECT_EQ(first.source, commands::CommandSource::startup);
    EXPECT_EQ(first.kind, commands::CommandQueueEventKind::fired);
    EXPECT_FALSE(first.list_finished);
    EXPECT_EQ(*server.read_paste_buffer("kept"), ";");
    const auto second = next_command_event(queue, server);
    ASSERT_TRUE(second.outcome);
    EXPECT_TRUE(second.list_finished);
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
    const auto first = next_command_event(queue, server);
    ASSERT_TRUE(first.outcome);
    EXPECT_EQ(first.outcome->output, "payload");
    EXPECT_EQ(*server.read_paste_buffer("retained"), "payload");
    const auto retained = *list;
    list.reset();
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    queue.clear();
    ASSERT_EQ(retained.size(), 1U);
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    const auto repeated = next_command_event(queue, server);
    ASSERT_TRUE(repeated.outcome);
    EXPECT_EQ(repeated.outcome->output, "payload");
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    const auto started = next_command_event(queue, server);
    ASSERT_TRUE(started.outcome);
    EXPECT_EQ(started.kind, commands::CommandQueueEventKind::fired);
    EXPECT_TRUE(started.outcome->output.empty());
    EXPECT_FALSE(started.list_finished);
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.has_runnable_work());
    EXPECT_EQ(queue.next_deadline(), state->deadline);
    EXPECT_FALSE(queue.advance_one(server));
    ASSERT_TRUE(next_command_event(sibling, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("sibling"), "open");
    EXPECT_FALSE(server.read_paste_buffer("suffix"));
    state->ready = true;
    const auto resumed = next_command_event(queue, server);
    ASSERT_TRUE(resumed.outcome);
    EXPECT_EQ(resumed.kind, commands::CommandQueueEventKind::resumed);
    EXPECT_FALSE(resumed.list_finished);
    EXPECT_EQ(resumed.outcome->output, "released");
    EXPECT_EQ(state->executions, 1U);
    EXPECT_EQ(state->retirements, 1U);
    EXPECT_FALSE(queue.waiting());
    EXPECT_TRUE(queue.has_runnable_work());
    EXPECT_FALSE(queue.next_deadline());
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    const auto failed_event = next_command_event(queue, server);
    ASSERT_FALSE(failed_event.outcome);
    EXPECT_EQ(failed_event.outcome.error().operation, "probe-fail");
    EXPECT_TRUE(failed_event.list_finished);
    EXPECT_EQ(*server.read_paste_buffer("prefix"), "kept");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    const auto parse_error = next_command_event(queue, server);
    ASSERT_FALSE(parse_error.outcome);
    EXPECT_EQ(parse_error.source, commands::CommandSource::submitted);
    EXPECT_EQ(parse_error.outcome.error().message, "parse rejected");
    EXPECT_TRUE(parse_error.list_finished);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    const auto failed = next_command_event(queue, server);
    ASSERT_FALSE(failed.outcome);
    EXPECT_TRUE(failed.list_finished);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("later"), "kept");
    const auto parse_error = next_command_event(queue, server);
    ASSERT_FALSE(parse_error.outcome);
    EXPECT_EQ(parse_error.outcome.error().message, "separate parse error");
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    const auto separate_failure = next_command_event(queue, server);
    ASSERT_FALSE(separate_failure.outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    ASSERT_TRUE(next_command_event(sibling, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("prefix"), "kept");
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    ASSERT_TRUE(next_command_event(sibling, server).outcome);
    sibling.clear();
    EXPECT_EQ(state->retirements, 1U);
    EXPECT_TRUE(queue.waiting());
    state->failure = TmuxError{TmuxErrorCode::invalid_argument, "continuation rejected"};
    state->ready = true;
    const auto failed = next_command_event(queue, server);
    ASSERT_FALSE(failed.outcome);
    EXPECT_EQ(failed.kind, commands::CommandQueueEventKind::resumed);
    EXPECT_EQ(failed.outcome.error().operation, "probe-wait");
    EXPECT_EQ(state->retirements, 2U);
    EXPECT_EQ(state->executions, 2U);
    EXPECT_EQ(state->resumes, 1U);
    EXPECT_FALSE(queue.waiting());
    const auto diagnostic = next_command_event(queue, server);
    ASSERT_FALSE(diagnostic.outcome);
    EXPECT_EQ(diagnostic.outcome.error().message, "retained diagnostic");
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    ASSERT_EQ(state->fired_client, *first);
    EXPECT_FALSE(queue.advance_one(server));
    EXPECT_EQ(state->resumed_client, *first);
    state->ready = true;
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("admission"), std::to_string(first->value));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_EQ(state->fired_client, *second);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_EQ(state->resumed_client, *second);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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
    ASSERT_TRUE(next_command_event(queue, server).outcome);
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

/** @brief Preserve batch and nested insertion order while a waiting parent permits sibling work. */
TEST(CommandQueue, InsertedBatchesWaitBehindParentAndPrecedeItsSuffix) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    auto grandchild =
        commands::CommandList::from_control_text(*catalog, "pw grandchild grandchild");
    ASSERT_TRUE(grandchild);
    const auto child_state = std::make_shared<InsertionState>();
    child_state->children.push_back(*grandchild);
    child_state->observe_completion = true;
    InsertProbeCommand::current = child_state;
    auto child = commands::CommandList::from_control_text(*catalog, "probe-insert child");
    auto second = commands::CommandList::from_control_text(*catalog, "pw second second");
    ASSERT_TRUE(child && second);
    const auto parent_state = std::make_shared<InsertionState>();
    parent_state->children = {*child, *second};
    parent_state->observe_completion = true;
    parent_state->wait = std::make_shared<AwaitState>();
    InsertProbeCommand::current = parent_state;
    auto parent =
        commands::CommandList::from_control_text(*catalog, "probe-insert parent; pw suffix suffix");
    auto sibling_list = commands::CommandList::from_control_text(*catalog, "pw sibling sibling");
    ASSERT_TRUE(parent && sibling_list);
    Server server;
    commands::CommandQueue queue;
    commands::CommandQueue sibling;
    const auto completion = queue.enqueue_observed(*parent, {}, commands::CommandSource::startup);
    ASSERT_TRUE(completion);
    ASSERT_TRUE(sibling.enqueue(*sibling_list, {}, commands::CommandSource::submitted));
    const auto fired = next_command_event(queue, server);
    ASSERT_TRUE(fired.outcome);
    EXPECT_FALSE(fired.list_finished);
    ASSERT_TRUE(parent_state->completion);
    EXPECT_EQ(*parent_state->completion, *completion);
    EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
    ASSERT_EQ(parent_state->admissions.size(), 2U);
    ASSERT_FALSE(parent_state->admissions[0]);
    ASSERT_FALSE(parent_state->admissions[1]);
    const auto third = commands::CommandList::from_control_text(*catalog, "pw third third");
    const auto fourth = commands::CommandList::from_control_text(*catalog, "pw fourth fourth");
    ASSERT_TRUE(third && fourth);
    parent_state->children = {*third};
    parent_state->insert_on_resume = true;
    parent_state->insert_while_waiting = true;
    EXPECT_FALSE(queue.advance_one(server));
    EXPECT_FALSE(server.read_paste_buffer("child"));
    ASSERT_TRUE(next_command_event(sibling, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("sibling"), "sibling");
    parent_state->children = {*fourth};
    parent_state->wait->ready = true;
    const auto resumed = next_command_event(queue, server);
    ASSERT_TRUE(resumed.outcome);
    EXPECT_EQ(resumed.kind, commands::CommandQueueEventKind::resumed);
    EXPECT_FALSE(resumed.list_finished);
    EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
    for (const auto label : {"child", "grandchild", "second", "third", "fourth", "suffix"}) {
        const auto event = next_command_event(queue, server);
        ASSERT_TRUE(event.outcome) << label;
        EXPECT_EQ(event.outcome->output, label);
        EXPECT_EQ(event.source, commands::CommandSource::startup);
        EXPECT_EQ(event.list_finished, std::string_view(label) == "suffix");
        EXPECT_EQ(completion->state(), std::string_view(label) == "suffix"
                                           ? commands::CommandCompletionState::finished
                                           : commands::CommandCompletionState::pending);
        const auto stored = server.read_paste_buffer(label);
        ASSERT_TRUE(stored) << label;
        EXPECT_EQ(*stored, label);
    }
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(child_state->completion);
    EXPECT_EQ(*child_state->completion, *completion);
    EXPECT_EQ(parent_state->wait->executions, 1U);
    EXPECT_EQ(parent_state->wait->retirements, 1U);
}

/** @brief Retain accepted independent children when parent failure removes repeated stored groups.
 */
TEST(CommandQueue, ParentFailureKeepsInsertedChildrenAndTheirCompletionBoundary) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto child = commands::CommandList::from_control_text(*catalog, "pw child child");
    const auto later = commands::CommandList::from_control_text(*catalog, "pw later later");
    ASSERT_TRUE(child && later);
    const auto state = std::make_shared<InsertionState>();
    state->children.push_back(*child);
    state->fail_after_insertion = true;
    state->observe_completion = true;
    InsertProbeCommand::current = state;
    const auto parent =
        commands::CommandList::from_control_text(*catalog, "probe-insert parent; pw skipped never");
    ASSERT_TRUE(parent);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::startup));
    const auto pruned = queue.enqueue_observed(*parent, {}, commands::CommandSource::submitted);
    ASSERT_TRUE(pruned);
    ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::invalid_argument, "retained diagnostic"},
                                    commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    const auto failed = next_command_event(queue, server);
    ASSERT_FALSE(failed.outcome);
    EXPECT_EQ(failed.outcome.error().operation, "probe-insert");
    EXPECT_FALSE(failed.list_finished);
    EXPECT_EQ(pruned->state(), commands::CommandCompletionState::finished);
    ASSERT_TRUE(state->completion);
    EXPECT_EQ(state->completion->state(), commands::CommandCompletionState::pending);
    const auto inserted = next_command_event(queue, server);
    ASSERT_TRUE(inserted.outcome);
    EXPECT_EQ(inserted.outcome->output, "child");
    EXPECT_EQ(inserted.source, commands::CommandSource::startup);
    EXPECT_TRUE(inserted.list_finished);
    EXPECT_EQ(state->completion->state(), commands::CommandCompletionState::finished);
    const auto diagnostic = next_command_event(queue, server);
    ASSERT_FALSE(diagnostic.outcome);
    EXPECT_EQ(diagnostic.outcome.error().message, "retained diagnostic");
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_EQ(*server.read_paste_buffer("parent"), "parent");
    EXPECT_EQ(state->admissions.size(), 1U);
}

/** @brief Include staged batches in item and byte bounds without reserving rejected ownership. */
TEST(CommandQueue, InsertionBoundsIncludeEarlierAcceptedBatches) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    for (const bool byte_bound : {false, true}) {
        SCOPED_TRACE(byte_bound ? "argument bytes" : "item count");
        const auto state = std::make_shared<InsertionState>();
        const auto first = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "accepted", std::string(byte_bound ? 40000 : 1, 'a')});
        const auto rejected = commands::CommandList::from_control_text(
            *catalog, byte_bound ? "pw forbidden '" + std::string(40000, 'x') + "'"
                                 : "pw forbidden one; pw forbidden2 two");
        const auto last =
            commands::CommandList::from_control_text(*catalog, "pw accepted2 accepted2");
        ASSERT_TRUE(first && rejected && last);
        state->children = {*first, *rejected, *last};
        InsertProbeCommand::current = state;
        const auto parent = commands::CommandList::from_control_text(
            *catalog, "probe-insert parent; pw suffix suffix");
        const auto filler = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "filler", std::string(byte_bound ? 64000 : 1, 'f')});
        ASSERT_TRUE(parent && filler);
        Server server;
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::submitted));
        for (unsigned index = 0; index < (byte_bound ? 3U : 252U); ++index)
            ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        ASSERT_EQ(state->admissions.size(), 3U);
        ASSERT_FALSE(state->admissions[0]);
        ASSERT_EQ(state->admissions[1], TmuxErrorCode::backpressure);
        ASSERT_FALSE(state->admissions[2]);
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        EXPECT_TRUE(server.read_paste_buffer("accepted"));
        const auto accepted_last = next_command_event(queue, server);
        ASSERT_TRUE(accepted_last.outcome);
        EXPECT_EQ(accepted_last.outcome->output, "accepted2");
        const auto suffix = next_command_event(queue, server);
        ASSERT_TRUE(suffix.outcome);
        EXPECT_EQ(suffix.outcome->output, "suffix");
        EXPECT_FALSE(server.read_paste_buffer("forbidden"));
        EXPECT_FALSE(server.read_paste_buffer("forbidden2"));
        queue.clear();
        ASSERT_TRUE(queue.enqueue(*last, {}, commands::CommandSource::submitted));
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Reject every member when their combined item or byte charge exceeds available capacity.
 */
TEST(CommandQueue, MemberAdmissionRejectsWholeBatchAtBothBounds) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    for (const bool byte_bound : {false, true}) {
        SCOPED_TRACE(byte_bound ? "member bytes" : "member items");
        const auto first = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "forbidden", std::string(byte_bound ? 40000 : 1, 'a')});
        const auto second = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "forbidden2", std::string(byte_bound ? 40000 : 1, 'b')});
        ASSERT_TRUE(first && second);
        const auto state = std::make_shared<InsertionState>();
        state->children = {*first, *second};
        state->share_child_context = true;
        InsertProbeCommand::current = state;
        const auto parent = commands::CommandList::from_control_text(
            *catalog, "probe-insert parent; pw suffix suffix");
        const auto filler = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "filler", std::string(byte_bound ? 64000 : 1, 'f')});
        ASSERT_TRUE(parent && filler);
        Server server;
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*parent, {}, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        for (unsigned index = 0; index < (byte_bound ? 3U : 253U); ++index)
            ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
        const auto rejected =
            queue.enqueue_observed(state->children, {}, commands::CommandSource::submitted);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        EXPECT_EQ(state->admissions,
                  (std::vector<std::optional<TmuxErrorCode>>{TmuxErrorCode::backpressure}));
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
        const auto suffix = next_command_event(queue, server);
        ASSERT_TRUE(suffix.outcome);
        EXPECT_EQ(suffix.outcome->output, "suffix");
        EXPECT_TRUE(suffix.list_finished);
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
        while (!queue.empty())
            ASSERT_TRUE(next_command_event(queue, server).outcome);
        EXPECT_FALSE(server.read_paste_buffer("forbidden"));
        EXPECT_FALSE(server.read_paste_buffer("forbidden2"));
        EXPECT_TRUE(server.read_paste_buffer("filler"));
        EXPECT_TRUE(server.read_paste_buffer("suffix"));
    }
}

/** @brief Reject entire deferred-cause batches when their later entries exceed staged capacity. */
TEST(CommandQueue, SourceFileDiagnosticAdmissionIsAtomicAtBothBounds) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    for (const bool byte_bound : {false, true}) {
        SCOPED_TRACE(byte_bound ? "diagnostic bytes" : "diagnostic items");
        const auto state = std::make_shared<InsertionState>();
        const auto child = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "child", std::string(byte_bound ? 40000 : 1, 'a')});
        ASSERT_TRUE(child);
        state->children = {*child};
        state->source_file_causes = {
            {{TmuxErrorCode::io, "first"}, configuration::SourceFileDiagnosticOrigin::read},
            {{TmuxErrorCode::io, std::string(byte_bound ? 40000 : 1, 'b')},
             configuration::SourceFileDiagnosticOrigin::configuration}};
        InsertProbeCommand::current = state;
        const auto parent = commands::CommandList::from_control_text(
            *catalog, "probe-insert parent; pw suffix suffix");
        const auto filler = commands::CommandList::from_arguments(
            *catalog,
            std::vector<std::string>{"pw", "filler", std::string(byte_bound ? 64000 : 1, 'f')});
        ASSERT_TRUE(parent && filler);
        Server server;
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::startup));
        for (unsigned index = 0; index < (byte_bound ? 3U : 252U); ++index)
            ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
        const auto fired = next_command_event(queue, server);
        ASSERT_TRUE(fired.outcome);
        ASSERT_EQ(state->admissions.size(), 2U);
        EXPECT_FALSE(state->admissions[0]);
        EXPECT_EQ(state->admissions[1], TmuxErrorCode::backpressure);
        unsigned diagnostics = 0;
        while (!queue.empty()) {
            const auto event = next_command_event(queue, server);
            diagnostics +=
                event.kind == commands::CommandQueueEventKind::source_file_read_error ||
                event.kind == commands::CommandQueueEventKind::source_file_configuration_error;
        }
        EXPECT_EQ(diagnostics, 0U);
        EXPECT_EQ(*server.read_paste_buffer("suffix"), "suffix");
    }
}

/** @brief Fork child context without allowing child mutation to replace the parent's suffix state.
 */
TEST(CommandQueue, InsertedContextsRemainIndependentAndDelayStartupCompletion) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    Server server;
    const auto first = StockClientLifecycle::accept(server);
    const auto second = StockClientLifecycle::accept(server);
    ASSERT_TRUE(first && second);
    const auto child_state = std::make_shared<InsertionState>();
    child_state->replacement = commands::CommandContext{*second};
    InsertProbeCommand::current = child_state;
    const auto child = commands::CommandList::from_control_text(
        *catalog, "probe-insert child; probe-context child-context");
    ASSERT_TRUE(child);
    const auto parent_state = std::make_shared<InsertionState>();
    parent_state->children.push_back(*child);
    InsertProbeCommand::current = parent_state;
    const auto parent = commands::CommandList::from_control_text(
        *catalog, "probe-insert parent; probe-context parent-context");
    const auto sole_parent =
        commands::CommandList::from_control_text(*catalog, "probe-insert sole");
    ASSERT_TRUE(parent && sole_parent);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {*first}, commands::CommandSource::startup));
    for (unsigned index = 0; index < 4; ++index) {
        const auto event = next_command_event(queue, server);
        ASSERT_TRUE(event.outcome);
        EXPECT_EQ(event.list_finished, index == 3);
    }
    EXPECT_EQ(*server.read_paste_buffer("child-context"), std::to_string(second->value));
    EXPECT_EQ(*server.read_paste_buffer("parent-context"), std::to_string(first->value));
    ASSERT_TRUE(queue.enqueue(*sole_parent, {*first}, commands::CommandSource::startup));
    for (unsigned index = 0; index < 3; ++index) {
        const auto event = next_command_event(queue, server);
        ASSERT_TRUE(event.outcome);
        EXPECT_EQ(event.list_finished, index == 2);
    }
    EXPECT_TRUE(queue.empty());
}

/** @brief Share target changes across waiting members and their failures while isolating the
 * caller.
 */
TEST(CommandQueue, InsertedMembersShareTargetsAcrossWaitsAndFailures) {
    const auto api = build_server_api_catalogs();
    ASSERT_TRUE(api);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<InsertProbeCommand>());
    ASSERT_TRUE(registry.add<AwaitProbeCommand>());
    ASSERT_TRUE(registry.add<SelectWindowCommand>());
    ASSERT_TRUE(registry.add<HasSessionCommand>());
    ASSERT_TRUE(registry.add<DisplayMessageCommand>());
    const auto catalog = std::move(registry).freeze(api->native_operations);
    ASSERT_TRUE(catalog);
    for (const bool fail_first : {false, true}) {
        SCOPED_TRACE(fail_first ? "failed member" : "successful member");
        Server server;
        const auto session = server.create_session("members", "/bin/cat");
        ASSERT_TRUE(session);
        ASSERT_TRUE(server.rename_window(session->window, "first"));
        const auto second = server.create_window(session->id, 1, "second", "/bin/cat");
        ASSERT_TRUE(second);
        const auto ready = std::make_shared<AwaitState>();
        AwaitProbeCommand::current = ready;
        const auto first_member = commands::CommandList::from_control_text(
            *catalog, fail_first ? "select-window -t members:1; probe-wait; "
                                   "has-session -t absent; display-message -p forbidden"
                                 : "select-window -t members:1; probe-wait");
        const auto second_member = commands::CommandList::from_control_text(
            *catalog, "display-message -p '#{window_name}'");
        ASSERT_TRUE(first_member && second_member);
        const auto state = std::make_shared<InsertionState>();
        state->children = {*first_member, *second_member};
        state->share_child_context = true;
        InsertProbeCommand::current = state;
        const auto parent = commands::CommandList::from_control_text(
            *catalog, "probe-insert parent; display-message -p '#{window_name}'");
        ASSERT_TRUE(parent);
        const commands::CommandContext context{
            .current = commands::CommandTarget{session->id, session->link, session->window,
                                               session->pane}};
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*parent, context, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        ASSERT_TRUE(next_command_event(queue, server).outcome);
        ASSERT_TRUE(queue.waiting());
        EXPECT_FALSE(queue.advance_one(server));
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
        ASSERT_TRUE(server.select_window(session->link));
        ready->ready = true;
        const auto resumed = next_command_event(queue, server);
        ASSERT_TRUE(resumed.outcome);
        EXPECT_EQ(resumed.kind, commands::CommandQueueEventKind::resumed);
        if (fail_first) {
            const auto failed = next_command_event(queue, server);
            ASSERT_FALSE(failed.outcome);
            EXPECT_EQ(failed.outcome.error().operation, "has-session");
            EXPECT_FALSE(failed.list_finished);
        }
        const auto member = next_command_event(queue, server);
        ASSERT_TRUE(member.outcome);
        EXPECT_EQ(member.outcome->output, "second\n");
        EXPECT_FALSE(member.list_finished);
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
        const auto caller = next_command_event(queue, server);
        ASSERT_TRUE(caller.outcome);
        EXPECT_EQ(caller.outcome->output, "first\n");
        EXPECT_TRUE(caller.list_finished);
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
        EXPECT_TRUE(queue.empty());
        EXPECT_EQ(ready->executions, 1U);
        EXPECT_EQ(ready->retirements, 1U);
    }
}

/** @brief Insert on readiness with a fresh invocation and cancel published children with the head.
 */
TEST(CommandQueue, ResumedInsertionAndCancellationOwnTheirResources) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto child = commands::CommandList::from_control_text(*catalog, "pw child child");
    ASSERT_TRUE(child);
    const auto state = std::make_shared<InsertionState>();
    state->children.push_back(*child);
    state->wait = std::make_shared<AwaitState>();
    state->insert_on_resume = true;
    InsertProbeCommand::current = state;
    const auto parent = commands::CommandList::from_control_text(*catalog, "probe-insert parent");
    ASSERT_TRUE(parent);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::startup));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_TRUE(state->admissions.empty());
    EXPECT_FALSE(queue.advance_one(server));
    state->wait->ready = true;
    const auto resumed = next_command_event(queue, server);
    ASSERT_TRUE(resumed.outcome);
    ASSERT_EQ(state->admissions.size(), 1U);
    ASSERT_FALSE(state->admissions[0]);
    EXPECT_FALSE(resumed.list_finished);
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_EQ(*server.read_paste_buffer("child"), "child");
    const auto failing_parent = commands::CommandList::from_control_text(
        *catalog, "probe-insert failed-parent; pw skipped never");
    ASSERT_TRUE(failing_parent);
    state->wait->ready = false;
    state->wait->failure = TmuxError{TmuxErrorCode::invalid_argument, "resume rejected"};
    ASSERT_TRUE(queue.enqueue(*failing_parent, {}, commands::CommandSource::startup));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    state->wait->ready = true;
    const auto failed = next_command_event(queue, server);
    ASSERT_FALSE(failed.outcome);
    EXPECT_EQ(failed.kind, commands::CommandQueueEventKind::resumed);
    EXPECT_EQ(failed.outcome.error().operation, "probe-insert");
    EXPECT_FALSE(failed.list_finished);
    const auto surviving_child = next_command_event(queue, server);
    ASSERT_TRUE(surviving_child.outcome);
    EXPECT_EQ(surviving_child.outcome->output, "child");
    EXPECT_TRUE(surviving_child.list_finished);
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_TRUE(queue.empty());
    state->wait->failure.reset();
    state->insert_on_resume = false;
    state->wait->ready = false;
    const auto canceled_child =
        commands::CommandList::from_control_text(*catalog, "pw canceled-child never");
    ASSERT_TRUE(canceled_child);
    state->children = {*canceled_child};
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::startup));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_TRUE(queue.waiting());
    queue.clear();
    EXPECT_EQ(state->wait->retirements, 3U);
    EXPECT_EQ(state->wait->executions, 3U);
    state->wait->ready = true;
    EXPECT_FALSE(queue.advance_one(server));
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("canceled-child"));
    EXPECT_EQ(*server.read_paste_buffer("parent"), "parent");
}

/** @brief Publish accepted children and retire consumed commands before propagating an exception.
 */
TEST(CommandQueue, EscapingExceptionsKeepAcceptedChildrenAndReleaseTheTurn) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto child = commands::CommandList::from_control_text(*catalog, "pw child child");
    const auto later = commands::CommandList::from_control_text(*catalog, "pw later later");
    ASSERT_TRUE(child && later);
    const auto state = std::make_shared<InsertionState>();
    state->children.push_back(*child);
    state->throw_after_insertion = true;
    state->save_invocation = true;
    InsertProbeCommand::current = state;
    const auto parent =
        commands::CommandList::from_control_text(*catalog, "probe-insert parent; pw skipped never");
    ASSERT_TRUE(parent);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::startup));
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    EXPECT_THROW(queue.advance_one(server), std::runtime_error);
    const auto accepted = next_command_event(queue, server);
    ASSERT_TRUE(accepted.outcome);
    EXPECT_EQ(accepted.outcome->output, "child");
    EXPECT_TRUE(accepted.list_finished);
    EXPECT_EQ(*server.read_paste_buffer("parent"), "parent");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    ASSERT_TRUE(next_command_event(queue, server).outcome);
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(state->saved_invocation);
    const auto inactive = state->saved_invocation->insert(*child, {});
    ASSERT_FALSE(inactive);
    EXPECT_EQ(inactive.error().code, TmuxErrorCode::invalid_argument);
    commands::CommandContext context;
    commands::CommandInvocation direct{server, context};
    const auto unqueued = direct.insert(*child, context);
    ASSERT_FALSE(unqueued);
    EXPECT_EQ(unqueued.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(direct.completion().error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(state->saved_invocation->completion().error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Keep each observed admission pending independently of earlier and later queue work. */
TEST(CommandQueue, CompletionIgnoresEarlierAndLaterAdmissions) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto first = commands::CommandList::from_control_text(*catalog, "pw first first");
    const auto second = commands::CommandList::from_control_text(*catalog, "pw second second");
    const auto third = commands::CommandList::from_control_text(*catalog, "pw third third");
    ASSERT_TRUE(first && second && third);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*first, {}, commands::CommandSource::startup));
    const auto observed = queue.enqueue_observed(*second, {}, commands::CommandSource::submitted);
    const auto later = queue.enqueue_observed(*third, {}, commands::CommandSource::submitted);
    ASSERT_TRUE(observed && later);
    EXPECT_NE(*observed, *later);
    EXPECT_EQ(observed->state(), commands::CommandCompletionState::pending);
    EXPECT_TRUE(next_command_event(queue, server).list_finished);
    EXPECT_EQ(observed->state(), commands::CommandCompletionState::pending);
    EXPECT_FALSE(server.read_paste_buffer("second"));
    EXPECT_TRUE(next_command_event(queue, server).list_finished);
    EXPECT_EQ(*server.read_paste_buffer("second"), "second");
    EXPECT_EQ(observed->state(), commands::CommandCompletionState::finished);
    EXPECT_EQ(later->state(), commands::CommandCompletionState::pending);
    queue.clear();
    EXPECT_EQ(observed->state(), commands::CommandCompletionState::finished);
    EXPECT_EQ(later->state(), commands::CommandCompletionState::cancelled);
    EXPECT_FALSE(server.read_paste_buffer("third"));
}

/** @brief Cancel unretired roots on queue destruction while preserving completed observations. */
TEST(CommandQueue, CompletionOutlivesQueueWithoutRetainingWork) {
    const auto catalog = probe_catalog();
    ASSERT_TRUE(catalog);
    const auto work = commands::CommandList::from_control_text(*catalog, "pw retained value");
    const auto tail = commands::CommandList::from_control_text(*catalog, "pw tail tail");
    const auto empty = commands::CommandList::from_configuration_text(*catalog, "", "empty.conf");
    ASSERT_TRUE(work && tail && empty);
    std::optional<commands::CommandCompletion> finished;
    std::optional<commands::CommandCompletion> cancelled;
    Server server;
    {
        commands::CommandQueue queue;
        const auto no_work = queue.enqueue_observed(std::array{*empty, *empty}, {},
                                                    commands::CommandSource::startup);
        ASSERT_TRUE(no_work);
        EXPECT_EQ(no_work->state(), commands::CommandCompletionState::finished);
        EXPECT_TRUE(queue.empty());
        auto first = queue.enqueue_observed(std::array{*empty, *work, *empty, *tail}, {},
                                            commands::CommandSource::submitted);
        ASSERT_TRUE(first);
        finished = std::move(*first);
        EXPECT_FALSE(next_command_event(queue, server).list_finished);
        EXPECT_EQ(finished->state(), commands::CommandCompletionState::pending);
        EXPECT_TRUE(next_command_event(queue, server).list_finished);
        auto second = queue.enqueue_observed(std::array{*work, *tail}, {},
                                             commands::CommandSource::submitted);
        ASSERT_TRUE(second);
        cancelled = std::move(*second);
        EXPECT_NE(*finished, *cancelled);
    }
    EXPECT_EQ(finished->state(), commands::CommandCompletionState::finished);
    EXPECT_EQ(cancelled->state(), commands::CommandCompletionState::cancelled);
    EXPECT_EQ(*server.read_paste_buffer("retained"), "value");
}
} // namespace tmux_cxx
