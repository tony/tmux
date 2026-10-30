#include "client/client_command_queue.hpp"
#include "client/client_key_input.hpp"
#include "client/client_status.hpp"
#include "client/client_terminal.hpp"
#include "client/client_terminal_routing.hpp"
#include "client/client_view.hpp"
#include "client/client_view_refresh.hpp"
#include "client/operations/detach_client_key_binding.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "key_table/key_binding_registry.hpp"
#include "key_table/server_key_tables.hpp"
#include "pane/pane.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/control_client.hpp"
#include "support/pane_output.hpp"
#include "window_link/operations/next_window_command.hpp"
#include "window_link/operations/previous_window_command.hpp"
#include "window_link/operations/select_window_command.hpp"
#include "window_link/register_key_bindings.hpp"

#include <tmux_cxx/paste_buffer/operations/set_paste_buffer.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/window/operations/create_window.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <pty.h>
#include <span>
#include <string>
#include <string_view>
#include <termios.h>
#include <unistd.h>
#include <utility>
#include <variant>
#include <vector>

namespace tmux_cxx::key_table {
using test::await_pane_output;
namespace {
constexpr SessionPrefixKeys default_prefixes{
    control_key('b'), std::nullopt}; ///< Tmux defaults used by isolated input-routing tests.

/** @brief Reference a command absent from the frozen command catalog. */
struct UnknownCommandBinding {
    static constexpr KeyBindingDescription description{"prefix", KeyCode{'x'}, "unknown-command"};
    ///< Missing command must reject startup before key lookup becomes available.
};

/** @brief Exercise canonical lookup without accepting a command's registered alias. */
template <bool Alias> struct CommandSpellingBinding {
    static constexpr KeyBindingDescription description{"prefix", KeyCode{':'},
                                                       Alias ? "ls" : "list-sessions"};
    ///< Alias and canonical fixtures share one otherwise valid key definition.
};

/** @brief Reject malformed command arguments while freezing the key catalog. */
struct InvalidArgumentsBinding {
    static constexpr std::array arguments{std::string_view{"-unsupported"}};
    ///< Deliberately unsupported list-sessions option.
    static constexpr KeyBindingDescription description{"prefix", KeyCode{'x'}, "list-sessions",
                                                       arguments};
    ///< Command identity is valid; its argument parser must reject this binding.
};

/** @brief Record fallback through a real queued buffer mutation. */
struct RootFallbackBinding {
    static constexpr std::array arguments{std::string_view{"-b"}, std::string_view{"root-fallback"},
                                          std::string_view{"visited"}};
    ///< Literal arguments prepared before the key catalog becomes available.
    static constexpr std::array notes{std::string_view{"root fallback support note"}};
    ///< Borrowed discovery metadata independent of command execution.
    static constexpr KeyBindingDescription description{"root", KeyCode{'x'}, "set-buffer",
                                                       arguments, notes};
    ///< Root-table command reached by an unmatched prefix key.
};

/** @brief Reject an empty note without reserving the valid root binding's key. */
struct EmptyNoteBinding {
    static constexpr std::array notes{std::string_view{}};
    ///< Explicitly malformed text, distinct from an absent note list.
    static constexpr KeyBindingDescription description{"root", KeyCode{'x'}, "set-buffer",
                                                       RootFallbackBinding::arguments, notes};
    ///< Valid command metadata with one invalid support note.
};

/** @brief Consume owned parsed strings so repeated keys require fresh command executions. */
struct StoreProbeCommand {
    /** @brief Own parsed buffer arguments independently of the key description. */
    struct Request {
        std::string name;  ///< Buffer receiving the prepared value.
        std::string bytes; ///< Value moved into each independent execution.
    };
    static inline unsigned reads = 0; ///< Preparations performed by the current test.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< Canonical spelling only.
    static constexpr std::array operations{SetPasteBuffer::description.id}; ///< Real mutation.
    static constexpr commands::CommandDescription description{"key-store", "key-store buffer data",
                                                              aliases, operations};
    ///< Registered command whose requests are consumed by execution.
    /** @brief Copy both literal arguments exactly once during catalog preparation. */
    static Result<Request> read(std::span<const std::string> arguments) {
        ++reads;
        if (arguments.size() != 2)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "two arguments required"});
        return Request{arguments[0], arguments[1]};
    }
    /** @brief Move one execution's strings into the server-owned buffer store. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request) {
        const auto stored =
            invocation.server.set_paste_buffer(std::move(request.name), std::move(request.bytes));
        if (!stored)
            return std::unexpected(stored.error());
        return commands::CommandOutcome{};
    }
};

/** @brief Reuse one parsed command definition across independent key invocations. */
struct StoreProbeBinding {
    static constexpr std::array arguments{std::string_view{"prepared"},
                                          std::string_view{"retained-value;"}};
    ///< Owned command requests must preserve these values across repeated invocation.
    static constexpr KeyBindingDescription description{"prefix", KeyCode{'s'}, "key-store",
                                                       arguments};
    ///< Command parser runs only while freezing this definition.
};

/** @brief Supply a permanent command failure without changing the pane's copy mode. */
struct FailProbeCommand {
    using Request = std::monostate;   ///< No argument state is required.
    static inline unsigned calls = 0; ///< Execution attempts performed by the current test.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< Canonical spelling only.
    static constexpr std::array operations{SetPasteBuffer::description.id}; ///< Valid dependency.
    static constexpr commands::CommandDescription description{"key-fail", "key-fail", aliases,
                                                              operations};
    ///< Recoverable execution failure following successful command preparation.
    /** @brief Reject arguments before admitting this argument-free command. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "no arguments required"});
        return Request{};
    }
    /** @brief Record one execution and report a permanent operation error. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &, Request) {
        ++calls;
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "selection exceeds the buffer limit"});
    }
};

/** @brief Admit a failing command from the persistent copy table. */
struct FailingCopyBinding {
    static constexpr KeyBindingDescription description{"copy-mode", control_key('w'), "key-fail"};
    ///< Failure belongs to the queued command, after the matched key is consumed.
};

/** @brief Record successful prefix retry through a queued stock command. */
struct RetryablePrefixBinding {
    static constexpr KeyBindingDescription description{"prefix", KeyCode{'r'}, "set-buffer",
                                                       RootFallbackBinding::arguments};
    ///< Queue capacity controls admission without a synthetic binding callback.
};

/** @brief Commit window creation before a command failure that must never repeat its effect. */
struct PostCreationFailureCommand {
    using Request = std::monostate;        ///< Creation uses the queued membership.
    static inline std::uint32_t calls = 0; ///< Creations performed by the current test.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< Canonical spelling only.
    static constexpr std::array operations{CreateWindow::description.id}; ///< Real creation.
    static constexpr commands::CommandDescription description{"key-create-fail", "key-create-fail",
                                                              aliases, operations};
    ///< Registered command preserving completed effects on recoverable failure.
    /** @brief Validate an argument-free command before queue admission. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "no arguments required"});
        return Request{};
    }
    /** @brief Preserve the created window while reporting the original backpressure error. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request) {
        if (!invocation.context.current)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "queued membership is absent"});
        const auto index = ++calls;
        const auto created = CreateWindow::execute(
            invocation.server, {invocation.context.current->session, index,
                                "created-" + std::to_string(index), "/bin/cat"});
        if (!created)
            return std::unexpected(created.error());
        return std::unexpected(TmuxError{
            TmuxErrorCode::backpressure, "post-creation backpressure", {}, "original-server"});
    }
};

/** @brief Admit the mutation-and-failure fixture through the normal key command path. */
struct PostCreationFailureBinding {
    static constexpr KeyBindingDescription description{"prefix", KeyCode{'c'}, "key-create-fail"};
    ///< The key is consumed before the queued command produces its effect.
};
} // namespace

/** @brief Duplicate, late, and unknown-command bindings fail before runtime lookup. */
TEST(KeyBindingRegistry, StartupValidationPrecedesImmutableLookup) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<DetachClientKeyBinding>());
    EXPECT_FALSE(registry.add<DetachClientKeyBinding>());
    const auto key_tables = std::move(registry).freeze(catalogs->stock_commands);
    ASSERT_TRUE(key_tables);
    EXPECT_FALSE(registry.add<DetachClientKeyBinding>());

    KeyBindingRegistry invalid;
    ASSERT_TRUE(invalid.add<UnknownCommandBinding>());
    const auto rejected = std::move(invalid).freeze(catalogs->stock_commands);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Freeze accepts canonical commands and rejects aliases or malformed literal arguments. */
TEST(KeyBindingRegistry, ValidatesCanonicalCommandsAndArguments) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    KeyBindingRegistry alias;
    ASSERT_TRUE(alias.add<CommandSpellingBinding<true>>());
    const auto noncanonical = std::move(alias).freeze(catalogs->stock_commands);
    ASSERT_FALSE(noncanonical);
    EXPECT_EQ(noncanonical.error().code, TmuxErrorCode::invalid_argument);
    KeyBindingRegistry invalid;
    ASSERT_TRUE(invalid.add<InvalidArgumentsBinding>());
    const auto unparseable = std::move(invalid).freeze(catalogs->stock_commands);
    ASSERT_FALSE(unparseable);
    EXPECT_EQ(unparseable.error().code, TmuxErrorCode::invalid_argument);
    KeyBindingRegistry valid;
    ASSERT_TRUE(valid.add<CommandSpellingBinding<false>>());
    const auto frozen = std::move(valid).freeze(catalogs->stock_commands);
    ASSERT_TRUE(frozen);
    EXPECT_TRUE(frozen->contains("prefix", KeyCode{':'}));
}

/** @brief Discovery retains argument and note metadata after rejecting an empty note atomically. */
TEST(KeyBindingRegistry, DiscoveryPreservesDescriptionsAndRejectsEmptyNotes) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    KeyBindingRegistry registry;
    const auto rejected = registry.add<EmptyNoteBinding>();
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    ASSERT_TRUE(registry.add<RootFallbackBinding>());
    ASSERT_TRUE(registry.add<DetachClientKeyBinding>());
    const auto catalog = std::move(registry).freeze(catalogs->stock_commands);
    ASSERT_TRUE(catalog);
    std::vector<const KeyBindingDescription *> descriptions;
    catalog->for_each_binding(
        /** @brief Retain immutable catalog descriptions without running commands. */
        [&](const KeyBindingDescription &description) { descriptions.push_back(&description); });
    ASSERT_EQ(descriptions.size(), 2U);
    EXPECT_EQ(descriptions[0]->table, "prefix");
    EXPECT_EQ(descriptions[0]->key, KeyCode{'d'});
    EXPECT_EQ(descriptions[1]->table, "root");
    EXPECT_EQ(descriptions[1]->key, KeyCode{'x'});
    EXPECT_EQ(descriptions[1]->command, "set-buffer");
    ASSERT_EQ(descriptions[1]->arguments.size(), 3U);
    EXPECT_EQ(descriptions[1]->arguments.data(), RootFallbackBinding::arguments.data());
    EXPECT_EQ(descriptions[1]->arguments.back(), "visited");
    ASSERT_EQ(descriptions[1]->notes.size(), 1U);
    EXPECT_EQ(descriptions[1]->notes.data(), RootFallbackBinding::notes.data());
    EXPECT_EQ(descriptions[1]->notes.front(), "root fallback support note");
}

/** @brief Frozen bindings parse once and create fresh execution state for every admitted key. */
TEST(KeyBindingRegistry, PreparedArgumentsSurviveRepeatedExecution) {
    Server server;
    const auto session = server.create_session("prepared-key", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<StoreProbeCommand>());
    const auto command_catalog =
        std::move(commands).freeze(ServerApiCatalogs::borrow(server).native_operations);
    ASSERT_TRUE(command_catalog);
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<StoreProbeBinding>());
    StoreProbeCommand::reads = 0;
    const auto catalog = std::move(registry).freeze(*command_catalog);
    ASSERT_TRUE(catalog);
    ServerKeyTables runtime_tables(*catalog);
    EXPECT_EQ(StoreProbeCommand::reads, 1U);
    KeyBindingInvocation invocation{
        server, *client, {session->id, session->link, session->window, session->pane}};
    for (unsigned execution = 0; execution < 2; ++execution) {
        const auto admitted = runtime_tables.invoke("prefix", KeyCode{'s'}, invocation);
        ASSERT_TRUE(admitted && *admitted);
        EXPECT_EQ(**admitted, KeyBindingEffect::client_commands_admitted);
        EXPECT_FALSE(server.read_paste_buffer("prepared"));
        ASSERT_TRUE(test::advance_client_commands(server, *client));
        const auto stored = server.read_paste_buffer("prepared");
        ASSERT_TRUE(stored);
        EXPECT_EQ(*stored, "retained-value;");
        ASSERT_TRUE(server.delete_paste_buffer("prepared"));
    }
    EXPECT_EQ(StoreProbeCommand::reads, 1U);
}

/** @brief An unbound prefix key admits a matching root command before consuming the key. */
TEST(ClientKeyInput, UnmatchedPrefixBindingRetriesRootTable) {
    Server server;
    const auto session = server.create_session("root-fallback", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<RootFallbackBinding>());
    const auto key_tables =
        std::move(registry).freeze(ServerApiCatalogs::borrow(server).stock_commands);
    ASSERT_TRUE(key_tables);
    ServerKeyTables runtime_tables(*key_tables);
    ClientKeyInput input;
    ASSERT_TRUE(input.append("\x02x"));
    const auto effect = input.route_pending(
        server, *client, {session->id, session->link, session->window, session->pane},
        default_prefixes, 0, runtime_tables);
    ASSERT_TRUE(effect);
    EXPECT_EQ(*effect, KeyBindingEffect::client_commands_admitted);
    EXPECT_FALSE(server.read_paste_buffer("root-fallback"));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(*server.read_paste_buffer("root-fallback"), "visited");
}

/** @brief Queued next-pane selection preserves the only pane in its window. */
TEST(ClientKeyInput, NextPaneBindingPreservesSinglePane) {
    Server server;
    const auto session = server.create_session("one-pane", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    KeyBindingInvocation invocation{
        server, *client, {session->id, session->link, session->window, session->pane}};
    const auto effect = ServerKeyTables::borrow(server).invoke("prefix", KeyCode{'o'}, invocation);
    ASSERT_TRUE(effect && *effect);
    EXPECT_EQ(**effect, KeyBindingEffect::client_commands_admitted);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(server.sessions().front().pane, session->pane);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
}

/** @brief Queue backpressure preserves the command key and prefix table until admission succeeds.
 */
TEST(ClientKeyInput, BindingBackpressurePreservesPrefixTable) {
    Server server;
    const auto session = server.create_session("prefix-capacity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<RetryablePrefixBinding>());
    const auto key_tables = std::move(registry).freeze(catalog);
    ASSERT_TRUE(key_tables);
    ServerKeyTables runtime_tables(*key_tables);
    const auto queue = ClientCommandQueue::borrow(server, *client);
    ASSERT_TRUE(queue);
    const auto filler =
        commands::CommandList::from_control_text(catalog, "has-session -t prefix-capacity");
    ASSERT_TRUE(filler);
    for (std::size_t index = 0; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(queue->get().enqueue(*filler, {*client}, commands::CommandSource::submitted));
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    ASSERT_TRUE(input.append("\x02r"));
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    const auto deferred =
        input.route_pending(server, *client, selection, default_prefixes, 0, runtime_tables);
    ASSERT_TRUE(deferred);
    EXPECT_EQ(*deferred, KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), empty_capacity - 1);
    EXPECT_FALSE(input.routing_deferred());
    EXPECT_FALSE(server.read_paste_buffer("root-fallback"));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    const auto retried =
        input.route_pending(server, *client, selection, default_prefixes, 0, runtime_tables);
    ASSERT_TRUE(retried);
    EXPECT_EQ(*retried, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(*server.read_paste_buffer("root-fallback"), "visited");
}

/** @brief A queued failure after creation preserves the suffix and never repeats the completed
 * effect. */
TEST(ClientKeyInput, PostCreationFailurePreservesSuffixAndRunsOnce) {
    Server server;
    const auto session = server.create_session("partial-window-key", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<PostCreationFailureCommand>());
    const auto command_catalog =
        std::move(commands).freeze(ServerApiCatalogs::borrow(server).native_operations);
    ASSERT_TRUE(command_catalog);
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<PostCreationFailureBinding>());
    const auto key_tables = std::move(registry).freeze(*command_catalog);
    ASSERT_TRUE(key_tables);
    ServerKeyTables runtime_tables(*key_tables);
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    constexpr std::string_view suffix = "retained\n";
    std::string burst{"\x02"
                      "c"};
    burst.append(suffix);
    ASSERT_TRUE(input.append(burst));
    PostCreationFailureCommand::calls = 0;
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    const auto admitted =
        input.route_pending(server, *client, selection, default_prefixes, 262144, runtime_tables);
    ASSERT_TRUE(admitted);
    EXPECT_EQ(*admitted, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(PostCreationFailureCommand::calls, 0U);
    EXPECT_EQ(input.read_capacity(), empty_capacity - suffix.size());
    const auto queue = ClientCommandQueue::borrow(server, *client);
    ASSERT_TRUE(queue);
    const auto failed = queue->get().advance_one(server, &*command_catalog);
    ASSERT_TRUE(failed);
    ASSERT_FALSE(failed->outcome);
    EXPECT_EQ(failed->outcome.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(failed->outcome.error().message, "post-creation backpressure");
    EXPECT_EQ(failed->outcome.error().operation, "key-create-fail");
    EXPECT_EQ(failed->outcome.error().server_instance, "original-server");
    EXPECT_TRUE(queue->get().empty());
    EXPECT_EQ(PostCreationFailureCommand::calls, 1U);
    EXPECT_EQ(server.window_links(session->id)->size(), 2U);
    EXPECT_EQ(server.sessions().front().link, session->link);
    EXPECT_EQ(server.sessions().front().pane, session->pane);
    const auto resumed =
        input.route_pending(server, *client, selection, default_prefixes, 262144, runtime_tables);
    ASSERT_TRUE(resumed);
    EXPECT_EQ(*resumed, KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    EXPECT_TRUE(server.pane_pty_write_pending(session->pane));
    EXPECT_EQ(PostCreationFailureCommand::calls, 1U);
    EXPECT_EQ(server.window_links(session->id)->size(), 2U);
}

/** @brief A failed queued copy action consumes only its key and retains the frozen mode and suffix.
 */
TEST(ClientKeyInput, PermanentActionFailureConsumesOnlyFailedKey) {
    Server server;
    const auto session = server.create_session("failed-copy-key", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto before = server.copy_mode(session->pane);
    ASSERT_TRUE(before && before->mode);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<FailProbeCommand>());
    const auto command_catalog =
        std::move(commands).freeze(ServerApiCatalogs::borrow(server).native_operations);
    ASSERT_TRUE(command_catalog);
    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<FailingCopyBinding>());
    const auto key_tables = std::move(registry).freeze(*command_catalog);
    ASSERT_TRUE(key_tables);
    ServerKeyTables runtime_tables(*key_tables);
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    ASSERT_TRUE(input.append("\x17\x1b[B"));
    FailProbeCommand::calls = 0;
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    const auto admitted = input.route_pending(server, *client, selection, default_prefixes, 0,
                                              runtime_tables, "copy-mode");
    ASSERT_TRUE(admitted);
    EXPECT_EQ(*admitted, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(input.read_capacity(), empty_capacity - 3);
    EXPECT_EQ(FailProbeCommand::calls, 0U);
    const auto queue = ClientCommandQueue::borrow(server, *client);
    ASSERT_TRUE(queue);
    const auto failed = queue->get().advance_one(server, &*command_catalog);
    ASSERT_TRUE(failed);
    ASSERT_FALSE(failed->outcome);
    EXPECT_EQ(failed->outcome.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(failed->outcome.error().operation, "key-fail");
    EXPECT_EQ(FailProbeCommand::calls, 1U);
    EXPECT_TRUE(queue->get().empty());
    const auto retained = server.copy_mode(session->pane);
    ASSERT_TRUE(retained && retained->mode);
    EXPECT_EQ(retained->display_revision, before->display_revision);
    EXPECT_EQ(retained->mode->lines, before->mode->lines);
    const auto suffix = input.route_pending(server, *client, selection, default_prefixes, 0,
                                            runtime_tables, "copy-mode");
    EXPECT_TRUE(suffix);
    EXPECT_EQ(FailProbeCommand::calls, 1U);
    EXPECT_EQ(input.read_capacity(), empty_capacity);
}

/** @brief A full FIFO rejects a key's command body without trapping later work or losing
 * attachment. */
TEST(ClientTerminalRouting, KeyCommandRejectionKeepsAttachmentAndReportsError) {
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    ASSERT_EQ(::fcntl(master_owner.get(), F_SETFL, O_NONBLOCK), 0);
    Server server;
    const auto session = server.create_session("reported-copy-error", "/bin/cat");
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
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto before = server.copy_mode(session->pane);
    ASSERT_TRUE(before);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    ASSERT_EQ(::write(master_owner.get(), "\x02:\x1b[B", 5), 5);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, *client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    const auto own = ClientCommandQueue::borrow(server, *client);
    ASSERT_TRUE(own);
    auto &queue = own->get();
    const auto tail = commands::CommandList::from_control_text(
        catalogs->stock_commands, "has-session -t reported-copy-error");
    ASSERT_TRUE(tail);
    for (std::size_t index = 3; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(queue.enqueue(*tail, {*client}, commands::CommandSource::submitted));
    const auto failure = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(failure);
    ASSERT_FALSE(failure->outcome);
    EXPECT_EQ(failure->outcome.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(server.copy_mode(session->pane)->display_revision, before->display_revision);
    ASSERT_TRUE(ClientCommandOutput::deliver(server, *client, failure->outcome));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_TRUE(queue.empty());
    ASSERT_EQ(server.clients().size(), 1U);
    EXPECT_EQ(server.clients().front().session, session->id);
    const auto retained = server.copy_mode(session->pane);
    ASSERT_TRUE(retained);
    ASSERT_TRUE(retained->mode);
    EXPECT_GE(retained->display_revision, before->display_revision);
    EXPECT_EQ(retained->mode->lines, before->mode->lines);
    ASSERT_TRUE(ClientViewRefresh::queue_invalidated(server).empty());
    auto routes = ClientTerminalRouting::capture(server);
    ASSERT_EQ(routes.size(), 1U);
    EXPECT_TRUE(routes.front().output_pending);
    EXPECT_FALSE(routes.front().key_deadline);
    EXPECT_FALSE(routes.front().key_routing_deferred);
    EXPECT_EQ(test::route_client_io(server, *client, 0, POLLOUT),
              ClientTerminalRouteOutcome::routed);
    std::array<char, 8192> message{};
    const auto received = ::read(master_owner.get(), message.data(), message.size());
    ASSERT_GT(received, 0);
    EXPECT_NE(std::string_view(message.data(), static_cast<std::size_t>(received))
                  .find("client command queue is full"),
              std::string_view::npos);
    EXPECT_EQ(server.clients().front().session, session->id);

    using namespace std::chrono_literals;
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    ASSERT_EQ(::write(master_owner.get(), "\x1b", 1), 1);
    EXPECT_EQ(test::route_client_io(server, *client, POLLIN, 0, start),
              ClientTerminalRouteOutcome::routed);
    routes = ClientTerminalRouting::capture(server);
    ASSERT_EQ(routes.size(), 1U);
    EXPECT_EQ(routes.front().key_deadline, start + 10ms);
    EXPECT_FALSE(routes.front().key_routing_deferred);
    EXPECT_EQ(test::route_client_io(server, *client, 0, 0, start + 10ms),
              ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    EXPECT_EQ(server.clients().front().session, session->id);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_deadline);
}

/** @brief Full view output retains a bounded latest error and delivers it without truncating the
 * view. */
TEST(ClientTerminal, LatestErrorSurvivesFullOutputQueue) {
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    ASSERT_EQ(::fcntl(master_owner.get(), F_SETFL, O_NONBLOCK), 0);
    auto terminal = ClientTerminal::adopt(posix::OwnedFd(::dup(slave_owner.get())),
                                          posix::OwnedFd(::dup(slave_owner.get())));
    ASSERT_TRUE(terminal);
    ASSERT_TRUE((*terminal)->activate());
    const std::string view(1048576, 'v');
    ASSERT_TRUE((*terminal)->queue_output(view));
    ClientStatus status;
    ASSERT_TRUE(status.show_error({TmuxErrorCode::invalid_argument, "superseded error"}));
    ASSERT_TRUE(status.show_error(
        {TmuxErrorCode::invalid_argument, "latest\x1b[2J error\x7f\n", "copy-selection"}));
    const auto size = (*terminal)->size();
    ClientWindowViewSnapshot window{
        WindowId{1},
        1,
        size,
        {{{PaneId{1}, 0, 0, size},
          {size,
           {},
           false,
           true,
           1,
           std::vector<terminal::TerminalCell>(static_cast<std::size_t>(size.rows) * size.columns)},
          true}}};
    ClientView renderer;
    renderer.record_queued_redraw(window, size);
    const auto redraw = renderer.compose_redraw(window, size, status.snapshot());
    ASSERT_TRUE(redraw);
    EXPECT_FALSE((*terminal)->queue_output(*redraw));
    EXPECT_TRUE(renderer.needs_redraw(window, size, status.snapshot()));
    std::size_t zero_budget = 0;
    ASSERT_TRUE((*terminal)->flush_output(zero_budget));
    EXPECT_TRUE((*terminal)->output_pending());
    EXPECT_TRUE((*terminal)->active());
    std::string delivered;
    delivered.reserve(view.size() + 512);
    std::array<char, 8192> bytes{};
    for (unsigned turn = 0; turn < 512 && ((*terminal)->output_pending() ||
                                           renderer.needs_redraw(window, size, status.snapshot()));
         ++turn) {
        if (!(*terminal)->output_pending()) {
            ASSERT_TRUE((*terminal)->queue_output(*redraw));
            renderer.record_queued_redraw(window, size, status.snapshot());
        }
        std::size_t budget = 4096;
        ASSERT_TRUE((*terminal)->flush_output(budget));
        for (;;) {
            const auto received = ::read(master_owner.get(), bytes.data(), bytes.size());
            if (received > 0) {
                delivered.append(bytes.data(), static_cast<std::size_t>(received));
            } else if (received < 0 && errno == EINTR) {
                continue;
            } else {
                ASSERT_EQ(received, -1);
                ASSERT_TRUE(errno == EAGAIN || errno == EWOULDBLOCK);
                break;
            }
        }
    }
    EXPECT_FALSE((*terminal)->output_pending());
    EXPECT_TRUE((*terminal)->active());
    ASSERT_GE(delivered.size(), view.size());
    EXPECT_EQ(std::string_view(delivered).substr(0, view.size()), view);
    const auto error = std::string_view(delivered).substr(view.size());
    EXPECT_NE(error.find("copy-selection: latest^[[2J error^?^J"), std::string_view::npos);
    EXPECT_EQ(error.find("superseded error"), std::string_view::npos);
    EXPECT_EQ(error.find("latest\x1b[2J"), std::string_view::npos);
    EXPECT_EQ(error.find('\x7f'), std::string_view::npos);
    EXPECT_EQ(error.find('\n'), std::string_view::npos);
    EXPECT_LE(error.size(), 512U);
}

/** @brief Fragmented raw keys retain complete encoded spans under backpressure and reach the
 * program unchanged. */
TEST(ClientKeyInput, FragmentedPassthroughPreservesAtomicRawKeys) {
    using namespace std::chrono_literals;
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    Server server;
    const auto session =
        server.create_session("raw-key-spans", "stty raw -echo; printf ready; exec cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(await_pane_output(server, session->pane, "ready"));
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    ASSERT_TRUE(input.append("\xe4"));
    ASSERT_TRUE(input.route_pending(server, ClientId{1}, selection, default_prefixes, 2,
                                    ServerKeyTables::borrow(server), "root", start));
    EXPECT_EQ(input.next_key_deadline(), start + 10ms);
    ASSERT_TRUE(input.append("\xb8\xad\x1b["));
    ASSERT_TRUE(input.route_pending(server, ClientId{1}, selection, default_prefixes, 2,
                                    ServerKeyTables::borrow(server), "root", start + 1ms));
    EXPECT_EQ(input.read_capacity(), empty_capacity - 5);
    EXPECT_FALSE(input.next_key_deadline());
    EXPECT_FALSE(server.pane_pty_write_pending(session->pane));
    ASSERT_TRUE(input.append("A\n"));
    const auto unicode = input.route_pending(server, ClientId{1}, selection, default_prefixes, 3,
                                             ServerKeyTables::borrow(server), "root", start + 2ms);
    ASSERT_TRUE(unicode);
    EXPECT_EQ(*unicode, KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), empty_capacity - 4);
    ASSERT_TRUE(input.route_pending(server, ClientId{1}, selection, default_prefixes, 2,
                                    ServerKeyTables::borrow(server), "root", start + 3ms));
    EXPECT_EQ(input.read_capacity(), empty_capacity - 4);
    EXPECT_FALSE(input.next_key_deadline());
    const auto arrow = input.route_pending(server, ClientId{1}, selection, default_prefixes, 3,
                                           ServerKeyTables::borrow(server), "root", start + 4ms);
    ASSERT_TRUE(arrow);
    EXPECT_EQ(*arrow, KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), empty_capacity - 1);
    ASSERT_TRUE(input.route_pending(server, ClientId{1}, selection, default_prefixes, 1,
                                    ServerKeyTables::borrow(server), "root", start + 5ms));
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    constexpr std::string_view raw{"\xe4\xb8\xad\x1b[A\n"};
    ASSERT_TRUE(await_pane_output(server, session->pane, raw));
    EXPECT_EQ(*server.read_pane_output(session->pane), std::string("ready") + std::string(raw));
}

/** @brief Persistent copy tables consume fragmented arrows and literal Escape expires without
 * another read. */
TEST(ClientKeyInput, CopyTableKeepsArrowsAndEscapeDeadline) {
    using namespace std::chrono_literals;
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    Server server;
    const auto session = server.create_session("copy-key-spans", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    ASSERT_TRUE(input.append("\x1b["));
    ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes, 0,
                                    ServerKeyTables::borrow(server), "copy-mode", start));
    EXPECT_EQ(input.next_key_deadline(), start + 10ms);
    ASSERT_TRUE(input.append("Bx\x1b[B"));
    ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes, 0,
                                    ServerKeyTables::borrow(server), "copy-mode", start + 1ms));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes, 0,
                                    ServerKeyTables::borrow(server), "copy-mode", start + 1ms));
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(server.copy_mode(session->pane)->mode->cursor.row, 2U);
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    EXPECT_FALSE(input.next_key_deadline());
    EXPECT_FALSE(server.pane_pty_write_pending(session->pane));
    ASSERT_TRUE(input.append("\x1b"));
    ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes, 0,
                                    ServerKeyTables::borrow(server), "copy-mode", start + 2ms));
    EXPECT_EQ(input.next_key_deadline(), start + 12ms);
    const auto cancelled =
        input.route_pending(server, *client, selection, default_prefixes, 0,
                            ServerKeyTables::borrow(server), "copy-mode", start + 12ms);
    ASSERT_TRUE(cancelled);
    EXPECT_EQ(*cancelled, KeyBindingEffect::client_commands_admitted);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_FALSE(server.copy_mode(session->pane)->mode);
    EXPECT_FALSE(input.next_key_deadline());
    EXPECT_EQ(input.read_capacity(), empty_capacity);
}

/** @brief Program EOF releases blocked passthrough while preserving later prefix controls and their
 * suffix. */
TEST(ClientKeyInput, ProgramEofReleasesPassthroughBeforePrefix) {
    Server server;
    const auto session = server.create_session("eof-prefix", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);

    // Spawn first so the child cannot briefly retain this fixture's PTY slave.
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    Pane pane(PaneId{1}, WindowId{1}, {24, 80});
    pane.pty.reset(master);
    posix::OwnedFd slave_owner(slave);
    ASSERT_EQ(::fcntl(pane.pty.get(), F_SETFL, O_NONBLOCK), 0);
    termios mode{};
    ASSERT_EQ(::tcgetattr(slave_owner.get(), &mode), 0);
    mode.c_lflag &= ~ECHO;
    ASSERT_EQ(::tcsetattr(slave_owner.get(), TCSANOW, &mode), 0);
    ASSERT_TRUE(pane.admit_program_input(std::string(262144, 'a')));

    KeyBindingRegistry registry;
    ASSERT_TRUE(registry.add<RootFallbackBinding>());
    const auto key_tables =
        std::move(registry).freeze(ServerApiCatalogs::borrow(server).stock_commands);
    ASSERT_TRUE(key_tables);
    ServerKeyTables runtime_tables(*key_tables);
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    ASSERT_TRUE(input.append("drop\x02xkeep"));
    const auto queued_capacity = input.read_capacity();
    const auto backpressured =
        input.route_pending(server, *client, selection, default_prefixes,
                            pane.client_program_input_capacity(), runtime_tables);
    ASSERT_TRUE(backpressured);
    EXPECT_EQ(*backpressured, KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), queued_capacity);
    EXPECT_FALSE(input.routing_deferred());

    ASSERT_EQ(::write(slave_owner.get(), "retained", 8), 8);
    slave_owner.reset();
    pane.advance_pty_io();
    ASSERT_EQ(pane.pty.get(), -1);
    ASSERT_FALSE(pane.program_input.accepting_input());
    ASSERT_EQ(pane.output.retained_bytes(), "retained");

    const auto control = input.route_pending(server, *client, selection, default_prefixes,
                                             pane.client_program_input_capacity(), runtime_tables);
    ASSERT_TRUE(control);
    EXPECT_EQ(*control, KeyBindingEffect::client_commands_admitted);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(*server.read_paste_buffer("root-fallback"), "visited");
    EXPECT_EQ(input.read_capacity(), empty_capacity - 4);
    const auto suffix = input.route_pending(server, *client, selection, default_prefixes,
                                            pane.client_program_input_capacity(), runtime_tables);
    ASSERT_TRUE(suffix);
    EXPECT_EQ(*suffix, KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), empty_capacity);

    std::string burst;
    for (unsigned int index = 0; index < 64; ++index) {
        burst.append("drop\x02!");
    }
    ASSERT_TRUE(input.append(burst));
    const auto buffered_capacity = input.read_capacity();
    input.begin_routing_turn();
    ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes,
                                    pane.client_program_input_capacity(), runtime_tables));
    EXPECT_TRUE(input.routing_deferred());
    // 64 decisions consume 21 complete groups and the next passthrough.
    EXPECT_EQ(input.read_capacity(), buffered_capacity + 21 * 6 + 4);
    for (unsigned int turn = 0; turn < 3 && input.routing_deferred(); ++turn) {
        input.begin_routing_turn();
        ASSERT_TRUE(input.route_pending(server, *client, selection, default_prefixes,
                                        pane.client_program_input_capacity(), runtime_tables));
    }
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    EXPECT_FALSE(input.routing_deferred());
}

/** @brief Input-producing bindings preserve coalesced ordinary bytes until capacity is resolved
 * again. */
TEST(ClientKeyInput, ProgramInputBindingsRetainSuffixAtCapacity) {
    for (const bool paste : {true, false}) {
        SCOPED_TRACE(paste ? "paste-buffer" : "send-prefix");
        Server server;
        const auto session = server.create_session("input-capacity", "/bin/cat");
        ASSERT_TRUE(session);
        const auto client = test::attached_control_client(server, session->id);
        ASSERT_TRUE(client);
        const auto catalogs = build_server_api_catalogs();
        ASSERT_TRUE(catalogs);
        const std::string retained(262143, 'x');
        if (paste) {
            ASSERT_TRUE(server.add_paste_buffer(retained));
        } else {
            ASSERT_TRUE(server.set_paste_buffer("prefill", retained));
            ASSERT_TRUE(server.paste_buffer_into_pane("prefill", session->pane));
        }
        ClientKeyInput input;
        const auto empty_capacity = input.read_capacity();
        ASSERT_TRUE(input.append(paste ? "\x02]xx" : "\x02\x02xx"));
        const ClientSelection selection{session->id, session->link, session->window, session->pane};

        const auto admitted =
            input.route_pending(server, *client, selection, default_prefixes, paste ? 262144 : 1,
                                ServerKeyTables::borrow(server));

        EXPECT_TRUE(admitted);
        if (!admitted) {
            continue;
        }
        EXPECT_EQ(*admitted, KeyBindingEffect::client_commands_admitted);
        ASSERT_TRUE(test::advance_client_commands(server, *client));
        EXPECT_EQ(input.read_capacity(), empty_capacity - 2);
        const auto resumed = input.route_pending(server, *client, selection, default_prefixes,
                                                 paste ? 1 : 0, ServerKeyTables::borrow(server));
        ASSERT_TRUE(resumed);
        EXPECT_EQ(input.read_capacity(), empty_capacity - (paste ? 1 : 2));
        const auto full = server.send_pane_input(session->pane, "x");
        ASSERT_FALSE(full);
        EXPECT_EQ(full.error().code, TmuxErrorCode::backpressure);
    }
}

/** @brief Resolving capacity between paste bindings preserves the same 64-decision turn limit. */
TEST(ClientKeyInput, ProgramInputBindingsShareRoutingAllowance) {
    Server server;
    const auto session = server.create_session("input-fairness", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.add_paste_buffer("x"));
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    std::string burst;
    for (unsigned int index = 0; index < 64; ++index) {
        burst.append("\x02]");
    }
    ASSERT_TRUE(input.append(burst));
    const ClientSelection selection{session->id, session->link, session->window, session->pane};

    for (unsigned int index = 0; index < 32; ++index) {
        const auto effect = input.route_pending(server, *client, selection, default_prefixes,
                                                262144 - index, ServerKeyTables::borrow(server));
        ASSERT_TRUE(effect);
        EXPECT_EQ(*effect, KeyBindingEffect::client_commands_admitted);
        ASSERT_TRUE(test::advance_client_commands(server, *client));
    }

    EXPECT_EQ(input.read_capacity(), empty_capacity - 64);
    EXPECT_TRUE(input.routing_deferred());
    const auto exhausted = input.route_pending(server, *client, selection, default_prefixes, 262112,
                                               ServerKeyTables::borrow(server));
    ASSERT_TRUE(exhausted);
    EXPECT_EQ(*exhausted, KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(input.read_capacity(), empty_capacity - 64);
    input.begin_routing_turn();
    const auto resumed = input.route_pending(server, *client, selection, default_prefixes, 262112,
                                             ServerKeyTables::borrow(server));
    ASSERT_TRUE(resumed);
    EXPECT_EQ(*resumed, KeyBindingEffect::client_commands_admitted);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(input.read_capacity(), empty_capacity - 62);
    EXPECT_FALSE(input.routing_deferred());
}

/** @brief Default split commands resolve their queued pane and select each new pane exactly once.
 */
TEST(ClientKeyInput, DefaultSplitBindingsQueueCanonicalCommands) {
    Server server;
    const auto session = server.create_session("key-splits", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    ClientKeyInput input;
    constexpr std::array<char, 2> left_right{2, '%'};
    ASSERT_TRUE(input.append({left_right.data(), left_right.size()}));

    const auto first_split = input.route_pending(
        server, *client, {session->id, session->link, session->window, session->pane},
        default_prefixes, 262144, ServerKeyTables::borrow(server));

    ASSERT_TRUE(first_split);
    EXPECT_EQ(*first_split, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    auto panes = server.panes(session->window);
    ASSERT_TRUE(panes);
    ASSERT_EQ(panes->size(), 2U);
    const auto active_after_first = std::ranges::find(*panes, true, &PaneSnapshot::active);
    ASSERT_NE(active_after_first, panes->end());
    EXPECT_NE(active_after_first->id, session->pane);
    constexpr std::array<char, 2> top_bottom{2, '"'};
    ASSERT_TRUE(input.append({top_bottom.data(), top_bottom.size()}));

    const auto second_split = input.route_pending(
        server, *client, {session->id, session->link, session->window, active_after_first->id},
        default_prefixes, 262144, ServerKeyTables::borrow(server));

    ASSERT_TRUE(second_split);
    EXPECT_EQ(*second_split, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    panes = server.panes(session->window);
    ASSERT_TRUE(panes);
    EXPECT_EQ(panes->size(), 3U);
    EXPECT_EQ(std::ranges::count(*panes, true, &PaneSnapshot::active), 1);
}

/** @brief Window creation retains coalesced shell input until routing resolves the new selected
 * pane. */
TEST(ClientKeyInput, NewWindowRetainsSuffixUntilSelectionIsResolved) {
    Server server;
    const auto original = server.create_session("window-key", "/bin/cat");
    ASSERT_TRUE(original);
    const auto reserved = server.create_window(original->id, 2, "reserved", "/bin/cat");
    ASSERT_TRUE(reserved);
    const auto reserved_panes = server.panes(reserved->window);
    ASSERT_TRUE(reserved_panes);
    ASSERT_EQ(reserved_panes->size(), 1U);
    const auto reserved_pane = reserved_panes->front().id;
    const auto other = server.create_session("other-window-key", "/bin/cat");
    ASSERT_TRUE(other);
    const auto client = test::attached_control_client(server, original->id);
    ASSERT_TRUE(client);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    ASSERT_TRUE(ServerKeyTables::borrow(server).contains("prefix", KeyCode{'c'}));
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    const std::string suffix = "printf '%s-%s\\n' WINDOW CREATED\n";
    std::string burst;
    burst.push_back('\x02');
    burst.push_back('c');
    burst.append(suffix);
    ASSERT_TRUE(input.append(burst));
    const ClientSelection original_selection{original->id, original->link, original->window,
                                             original->pane};

    const auto created = input.route_pending(server, *client, original_selection, default_prefixes,
                                             262144, ServerKeyTables::borrow(server));

    ASSERT_TRUE(created);
    ASSERT_EQ(*created, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.window_links(original->id)->size(), 2U);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(input.read_capacity(), empty_capacity - suffix.size());
    const auto links = server.window_links(original->id);
    ASSERT_TRUE(links);
    ASSERT_EQ(links->size(), 3U);
    const auto old_link = std::ranges::find(*links, original->link, &WindowLinkSnapshot::id);
    ASSERT_NE(old_link, links->end());
    EXPECT_EQ(old_link->index, 0U);
    EXPECT_EQ(old_link->window, original->window);
    const auto reserved_link = std::ranges::find(*links, reserved->id, &WindowLinkSnapshot::id);
    ASSERT_NE(reserved_link, links->end());
    EXPECT_EQ(reserved_link->index, 2U);
    EXPECT_EQ(reserved_link->window, reserved->window);
    const auto fresh_link = std::ranges::find(*links, 1U, &WindowLinkSnapshot::index);
    ASSERT_NE(fresh_link, links->end());
    const auto sessions = server.sessions();
    const auto selected = std::ranges::find(sessions, original->id, &SessionSnapshot::id);
    ASSERT_NE(selected, sessions.end());
    EXPECT_EQ(selected->link, fresh_link->id);
    EXPECT_EQ(selected->window, fresh_link->window);
    EXPECT_NE(selected->window, original->window);
    EXPECT_NE(selected->window, reserved->window);
    EXPECT_NE(selected->pane, original->pane);
    EXPECT_NE(selected->pane, reserved_pane);
    EXPECT_FALSE(server.pane_pty_write_pending(selected->pane));
    EXPECT_FALSE(server.pane_pty_write_pending(original->pane));
    EXPECT_FALSE(server.pane_pty_write_pending(reserved_pane));
    EXPECT_FALSE(server.pane_pty_write_pending(other->pane));
    const ClientSelection new_selection{selected->id, selected->link, selected->window,
                                        selected->pane};

    const auto admitted = input.route_pending(server, *client, new_selection, default_prefixes,
                                              262144, ServerKeyTables::borrow(server));

    ASSERT_TRUE(admitted);
    EXPECT_EQ(*admitted, KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    EXPECT_TRUE(server.pane_pty_write_pending(selected->pane));
    EXPECT_FALSE(server.pane_pty_write_pending(original->pane));
    EXPECT_FALSE(server.pane_pty_write_pending(reserved_pane));
    EXPECT_FALSE(server.pane_pty_write_pending(other->pane));
    const auto after = server.sessions();
    const auto unchanged = std::ranges::find(after, other->id, &SessionSnapshot::id);
    ASSERT_NE(unchanged, after.end());
    EXPECT_EQ(unchanged->link, other->link);
    EXPECT_EQ(unchanged->window, other->window);
    EXPECT_EQ(unchanged->pane, other->pane);
    EXPECT_EQ(server.window_links(original->id)->size(), 3U);
    const auto other_links = server.window_links(other->id);
    ASSERT_TRUE(other_links);
    ASSERT_EQ(other_links->size(), 1U);
    EXPECT_EQ(other_links->front().id, other->link);
    ASSERT_TRUE(await_pane_output(server, selected->pane, "WINDOW-CREATED"));
    const auto old_output = server.read_pane_output(original->pane);
    ASSERT_TRUE(old_output);
    EXPECT_EQ(old_output->find("WINDOW-CREATED"), std::string::npos);
    EXPECT_FALSE(server.pane_pty_write_pending(original->pane));
}

/** @brief Repeated queued selections share the routing budget and retain input for later turns. */
TEST(ClientKeyInput, LargeKeyBatchYieldsBeforeInputIsExhausted) {
    Server server;
    const auto session = server.create_session("key-burst", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    auto &key_tables = ServerKeyTables::borrow(server);
    ClientKeyInput input;
    const auto empty_capacity = input.read_capacity();
    std::string burst;
    for (unsigned int index = 0; index < 200; ++index)
        burst.append("\x02"
                     "o");
    ASSERT_TRUE(input.append(burst));
    const ClientSelection selection{session->id, session->link, session->window, session->pane};
    for (unsigned int turn = 0; turn < 7 && input.read_capacity() != empty_capacity; ++turn) {
        input.begin_routing_turn();
        const auto before = input.read_capacity();
        for (unsigned int key = 0; key < 32 && input.read_capacity() != empty_capacity; ++key) {
            const auto admitted = input.route_pending(server, *client, selection, default_prefixes,
                                                      262144, key_tables);
            ASSERT_TRUE(admitted);
            EXPECT_EQ(*admitted, KeyBindingEffect::client_commands_admitted);
            ASSERT_TRUE(test::advance_client_commands(server, *client));
        }
        EXPECT_GT(input.read_capacity(), before);
        if (input.read_capacity() != empty_capacity) {
            EXPECT_TRUE(input.routing_deferred());
            const auto capacity = input.read_capacity();
            const auto exhausted = input.route_pending(server, *client, selection, default_prefixes,
                                                       262144, key_tables);
            ASSERT_TRUE(exhausted);
            EXPECT_EQ(*exhausted, KeyBindingEffect::client_selection_unchanged);
            EXPECT_EQ(input.read_capacity(), capacity);
        }
    }
    EXPECT_EQ(input.read_capacity(), empty_capacity);
    EXPECT_FALSE(input.routing_deferred());
    EXPECT_FALSE(server.pane_pty_write_pending(session->pane));
    EXPECT_EQ(server.sessions().front().pane, session->pane);
}

/** @brief Each navigation binding requires its canonical command before catalog publication.
 */
TEST(KeyBindingRegistry, WindowKeysRequireRegisteredCommands) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const bool omit_next : {true, false}) {
        commands::CommandRegistry commands;
        ASSERT_TRUE(commands.add<SelectWindowCommand>());
        if (omit_next) {
            ASSERT_TRUE(commands.add<PreviousWindowCommand>());
        } else {
            ASSERT_TRUE(commands.add<NextWindowCommand>());
        }
        const auto command_catalog = std::move(commands).freeze(catalogs->native_operations);
        ASSERT_TRUE(command_catalog);
        KeyBindingRegistry registry;
        ASSERT_TRUE(register_window_link_key_bindings(registry));
        const auto rejected = std::move(registry).freeze(*command_catalog);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
        EXPECT_EQ(rejected.error().operation, omit_next ? "next-window" : "previous-window");
    }
}

/** @brief Sparse window keys wrap within their session and preserve independent shared-window
 * selections. */
TEST(ClientKeyInput, WindowKeysResolveSessionMemberships) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    ASSERT_TRUE(first);
    const auto client = test::attached_control_client(server, first->id);
    ASSERT_TRUE(client);
    const auto shared = server.create_window(first->id, 7, "shared", "/bin/cat");
    ASSERT_TRUE(shared);
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(second);
    const auto second_link = server.link_window(shared->window, second->id, 3);
    ASSERT_TRUE(second_link);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (std::uint32_t index = 0; index < 10; ++index) {
        EXPECT_TRUE(ServerKeyTables::borrow(server).contains("prefix", KeyCode{'0' + index}));
    }

    /** @brief Resolve a session's live selection before routing one complete prefix command. */
    const auto invoke_key = [&](SessionId session_id, char key) -> Result<KeyBindingEffect> {
        const auto sessions = server.sessions();
        const auto session = std::ranges::find(sessions, session_id, &SessionSnapshot::id);
        if (session == sessions.end()) {
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "test session is absent"});
        }
        const auto attached = server.attach_client(*client, session_id);
        if (!attached)
            return std::unexpected(attached.error());
        KeyBindingInvocation invocation{
            server, *client, {session->id, session->link, session->window, session->pane}};
        const auto admitted = ServerKeyTables::borrow(server).invoke(
            "prefix", KeyCode{static_cast<std::uint32_t>(key)}, invocation);
        if (!admitted)
            return std::unexpected(admitted.error());
        if (!*admitted)
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "fixture key is absent"});
        const auto queue = ClientCommandQueue::borrow(server, *client);
        if (!queue)
            return std::unexpected(queue.error());
        const auto result = queue->get().advance_one(server, &catalogs->stock_commands);
        EXPECT_TRUE(queue->get().empty());
        if (!result)
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "fixture command is absent"});
        if (!result->outcome)
            return std::unexpected(result->outcome.error());
        return **admitted;
    };

    const auto next = invoke_key(first->id, 'n');
    ASSERT_TRUE(next);
    EXPECT_EQ(*next, KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.sessions()[0].link, shared->id);
    EXPECT_EQ(server.sessions()[1].link, second->link);
    ASSERT_TRUE(invoke_key(first->id, 'n'));
    EXPECT_EQ(server.sessions()[0].link, first->link);
    ASSERT_TRUE(invoke_key(first->id, 'p'));
    EXPECT_EQ(server.sessions()[0].link, shared->id);
    ASSERT_TRUE(invoke_key(first->id, 'p'));
    EXPECT_EQ(server.sessions()[0].link, first->link);

    ASSERT_TRUE(invoke_key(second->id, '3'));
    EXPECT_EQ(server.sessions()[1].link, second_link->id);
    EXPECT_EQ(server.sessions()[0].link, first->link);
    ASSERT_TRUE(invoke_key(second->id, '0'));
    EXPECT_EQ(server.sessions()[1].link, second->link);
    const auto unchanged_revision = server.sessions()[1].revision;
    const auto absent = invoke_key(second->id, '9');
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.sessions()[1].revision, unchanged_revision);

    const auto foreign = invoke_key(first->id, '3');
    ASSERT_FALSE(foreign);
    EXPECT_EQ(foreign.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.sessions()[0].link, first->link);
    EXPECT_EQ(server.sessions()[1].link, second->link);

    ASSERT_TRUE(server.unlink_window(second_link->id));
    const auto remaining_revision = server.sessions()[1].revision;
    const auto single = invoke_key(second->id, 'n');
    ASSERT_FALSE(single);
    EXPECT_EQ(single.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.sessions()[1].revision, remaining_revision);
    EXPECT_EQ(server.window_links(first->id)->size(), 2U);
}
} // namespace tmux_cxx::key_table
