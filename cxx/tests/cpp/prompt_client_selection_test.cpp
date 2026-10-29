#include "client/attached_client_selection.hpp"
#include "client/client_command_output.hpp"
#include "client/client_command_queue.hpp"
#include "client/client_key_input.hpp"
#include "client/client_terminal_routing.hpp"
#include "client/client_view_refresh.hpp"
#include "client/operations/open_client_prompt.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_queue.hpp"
#include "platform/posix/owned_fd.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"
#include "session/session_activity.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <array>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <pty.h>
#include <unistd.h>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Retain the peer of one real attached terminal until its fixture finishes. */
struct PromptTerminal {
    ClientId client;       ///< Server-owned ordinary client using the slave.
    posix::OwnedFd master; ///< Owned peer keeping the terminal route alive.
};

/** @brief Identify and attach an owned PTY without borrowing the user's terminal. */
Result<PromptTerminal> attach_prompt_terminal(Server &server, SessionId session) {
    int master = -1;
    int slave = -1;
    winsize size{8, 40, 0, 0};
    if (::openpty(&master, &slave, nullptr, nullptr, &size) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, "cannot open fixture terminal"});
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    if (::fcntl(master, F_SETFD, FD_CLOEXEC) < 0 || ::fcntl(slave, F_SETFD, FD_CLOEXEC) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, "cannot isolate fixture terminal"});
    const auto client = StockClientLifecycle::accept(server);
    if (!client)
        return std::unexpected(client.error());
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::modern_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::interactive);
    if (auto identified = StockClientLifecycle::identify_terminal(
            server, *client, posix::OwnedFd(::fcntl(slave, F_DUPFD_CLOEXEC, 0)),
            posix::OwnedFd(::fcntl(slave, F_DUPFD_CLOEXEC, 0)), std::move(compatibility));
        !identified)
        return std::unexpected(identified.error());
    if (auto attached = server.attach_client(*client, session); !attached)
        return std::unexpected(attached.error());
    return PromptTerminal{*client, std::move(master_owner)};
}
/** @brief Exercise each default window command with an independent terminal and queue. */
class ClientKeyCommands : public ::testing::TestWithParam<char> {};

/** @brief Give navigation and digit cases stable, readable discovery names. */
std::string window_key_case_name(const ::testing::TestParamInfo<char> &info) {
    if (info.param == 'n')
        return "Next";
    if (info.param == 'p')
        return "Previous";
    return "Digit7";
}
} // namespace

/** @brief Hold suffix keys until window selection and its waiting after-hook finish exactly once.
 */
TEST_P(ClientKeyCommands, WindowSelectionRetainsInputThroughAfterHooks) {
    const auto key = GetParam();
    Server server;
    const auto session = server.create_session("key-hooks", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second = server.create_window(session->id, 7, "second", "/bin/cat");
    ASSERT_TRUE(second);
    const auto terminal = attach_prompt_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto &catalogs = ServerApiCatalogs::borrow(server);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-select-window",
                                "display-message -p '#{hook_arguments}'; wait-for key-release; "
                                "set-buffer -b hook-finished yes"));
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    const std::array<char, 4> input{2, key, 2, '%'};
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    /** @brief Route retained bytes without fabricating another terminal-read event. */
    const auto route = [&](short events = 0) {
        return ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs.key_tables,
                                                     events, 0, TerminalKeyDecoder::Clock::now(),
                                                     &catalogs.stock_commands);
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    ASSERT_FALSE(queue->get().empty());
    EXPECT_EQ(server.sessions().front().link, session->link);
    const auto selected = queue->get().advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(selected && selected->outcome);
    EXPECT_EQ(server.sessions().front().link, second->id);
    const auto arguments = queue->get().advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(arguments && arguments->outcome);
    EXPECT_EQ(arguments->outcome->output, key == '7' ? "-t :=7\n" : "\n");
    const auto hook = queue->get().advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(hook && hook->outcome && queue->get().waiting());
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 1U);
    ASSERT_TRUE(server.set_paste_buffer("independent", "responsive"));
    ASSERT_TRUE(server.signal_wait_channel("key-release"));
    ASSERT_TRUE(queue->get().advance_one(server, &catalogs.stock_commands));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 1U);
    const auto finished = queue->get().advance_one(server, &catalogs.stock_commands);
    ASSERT_TRUE(finished && finished->outcome && finished->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("hook-finished"), "yes");
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 2U);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 2U);
    EXPECT_TRUE(queue->get().empty());
}

INSTANTIATE_TEST_SUITE_P(WindowSelection, ClientKeyCommands, ::testing::Values('n', 'p', '7'),
                         window_key_case_name);

/** @brief Retain prompt input through editor disposal until the exact owning command root retires.
 */
TEST(OpenClientPrompt, PreservesRootOwnershipAcrossEditors) {
    Server server;
    const auto session = server.create_session("prompt-owner", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto list =
        commands::CommandList::from_control_text(catalogs->stock_commands, "list-sessions");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    const auto first = queue.enqueue_observed(*list, {}, commands::CommandSource::submitted);
    const auto second = queue.enqueue_observed(*list, {}, commands::CommandSource::submitted);
    ASSERT_TRUE(first && second);
    auto opened = OpenClientPrompt::execute(server, {terminal->client, {}, *first});
    ASSERT_TRUE(opened && *opened);
    auto duplicate = OpenClientPrompt::execute(server, {terminal->client, {}, *second});
    ASSERT_TRUE(duplicate);
    EXPECT_FALSE(*duplicate);
    opened->reset();
    auto competing = OpenClientPrompt::execute(server, {terminal->client, {}, *second});
    ASSERT_FALSE(competing);
    EXPECT_EQ(competing.error().code, TmuxErrorCode::backpressure);
    auto same_root = OpenClientPrompt::execute(server, {terminal->client, {}, *first});
    ASSERT_TRUE(same_root && *same_root);
    same_root->reset();
    ASSERT_TRUE(queue.advance_one(server));
    auto next_root = OpenClientPrompt::execute(server, {terminal->client, {}, *second});
    ASSERT_TRUE(next_root && *next_root);
    StockClientLifecycle::disconnect(server, terminal->client);
    const auto closed = (**next_root).take();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
    EXPECT_EQ(second->state(), commands::CommandCompletionState::pending);
}

/** @brief Reject missing attachments and retired roots before acquiring prompt input or status. */
TEST(OpenClientPrompt, ValidatesTerminalAndRootBeforeOpening) {
    Server server;
    const auto session = server.create_session("prompt-validation", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto list =
        commands::CommandList::from_control_text(catalogs->stock_commands, "list-sessions");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    const auto root = queue.enqueue_observed(*list, {}, commands::CommandSource::submitted);
    ASSERT_TRUE(root);
    const auto unidentified = StockClientLifecycle::accept(server);
    ASSERT_TRUE(unidentified);
    const auto invalid = OpenClientPrompt::execute(server, {*unidentified, {}, *root});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, TmuxErrorCode::unsupported);
    ASSERT_TRUE(server.detach_client(terminal->client));
    EXPECT_FALSE(OpenClientPrompt::execute(server, {terminal->client, {}, *root}));
    ASSERT_TRUE(server.attach_client(terminal->client, session->id));
    queue.clear();
    const auto cancelled = OpenClientPrompt::execute(server, {terminal->client, {}, *root});
    ASSERT_FALSE(cancelled);
    EXPECT_EQ(cancelled.error().code, TmuxErrorCode::closed);
    StockClientLifecycle::disconnect(server, terminal->client);
    const auto missing = OpenClientPrompt::execute(server, {terminal->client, {}, *root});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
}

/** @brief Detachment closes editing without retiring an independently owned command root. */
TEST(OpenClientPrompt, DetachmentReleasesEditingAndInputOwnership) {
    Server server;
    const auto session = server.create_session("prompt-detach", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto list =
        commands::CommandList::from_control_text(catalogs->stock_commands, "list-sessions");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    const auto first = queue.enqueue_observed(*list, {}, commands::CommandSource::submitted);
    const auto second = queue.enqueue_observed(*list, {}, commands::CommandSource::submitted);
    ASSERT_TRUE(first && second);
    auto edit = OpenClientPrompt::execute(server, {terminal->client, {}, *first});
    ASSERT_TRUE(edit && *edit);
    ASSERT_TRUE(server.detach_client(terminal->client));
    const auto closed = (**edit).take();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
    EXPECT_EQ(first->state(), commands::CommandCompletionState::pending);
    ASSERT_TRUE(server.attach_client(terminal->client, session->id));
    auto replacement = OpenClientPrompt::execute(server, {terminal->client, {}, *second});
    ASSERT_TRUE(replacement && *replacement);
}

/** @brief Invoking terminals take precedence while nonterminal clients use eligible activity
 * defaults. */
TEST(PromptClientSelection, PrefersInvokingTerminalAndEligibleFallback) {
    Server server;
    const auto first_session = server.create_session("first", "/bin/cat");
    const auto second_session = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first_session);
    ASSERT_TRUE(second_session);
    const auto first = attach_prompt_terminal(server, first_session->id);
    const auto second = attach_prompt_terminal(server, second_session->id);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), second->client);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {first->client}).value(),
              first->client);

    const auto control = StockClientLifecycle::accept(server);
    ASSERT_TRUE(control);
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::modern_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::control);
    ASSERT_TRUE(StockClientLifecycle::identify_command(server, *control, std::move(compatibility)));
    ASSERT_TRUE(server.attach_client(*control, first_session->id));
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {*control}).value(), first->client);
    EXPECT_EQ(AttachedClientSelection::resolve(server, {*control}).value(), *control);
    EXPECT_EQ(AttachedClientSelection::resolve(server, {}).value(), *control);

    const auto unattached = server.create_session("unattached", "/bin/cat");
    ASSERT_TRUE(unattached);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), second->client);
    EXPECT_EQ(AttachedClientSelection::resolve(server, {}).value(), *control);
    const auto unidentified = StockClientLifecycle::accept(server);
    ASSERT_TRUE(unidentified);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {*unidentified}).value(),
              second->client);
}

/** @brief Accepted input, attachment, and resumption change activity; resize and deferred input do
 * not. */
TEST(PromptClientSelection, UsesAcceptedActivityInsteadOfEntityRevisions) {
    Server server;
    const auto first_session = server.create_session("first", "/bin/cat");
    const auto second_session = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first_session);
    ASSERT_TRUE(second_session);
    const auto first = attach_prompt_terminal(server, first_session->id);
    const auto second = attach_prompt_terminal(server, first_session->id);
    const auto third = attach_prompt_terminal(server, second_session->id);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(third);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), third->client);

    const auto catalogs = build_server_api_catalogs();
    const auto prefixes = server.session_prefix_keys(first_session->id);
    ASSERT_TRUE(catalogs);
    ASSERT_TRUE(prefixes);
    const ClientSelection selection{first_session->id, first_session->link, first_session->window,
                                    first_session->pane};
    ClientKeyInput input;
    ASSERT_TRUE(input.append("x"));
    ASSERT_EQ(
        input.route_pending(server, first->client, selection, *prefixes, 0, catalogs->key_tables)
            .value(),
        key_table::KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), third->client);
    ASSERT_EQ(
        input.route_pending(server, first->client, selection, *prefixes, 1, catalogs->key_tables)
            .value(),
        key_table::KeyBindingEffect::pane_program_input_changed);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), first->client);

    ASSERT_TRUE(server.resize_client(second->client));
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), first->client);
    ASSERT_TRUE(StockClientLifecycle::resume(server, second->client));
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), second->client);
    ASSERT_TRUE(server.attach_client(first->client, first_session->id));
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), first->client);
    SessionActivity::record(server, second_session->id);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), third->client);
}

/** @brief Departure removes eligibility and a stale invoking identity cannot silently target
 * another client. */
TEST(PromptClientSelection, RevalidatesInvokingAndSelectedClients) {
    Server server;
    const auto missing = AttachedClientSelection::resolve_terminal(server, {});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
    const auto session = server.create_session("retained", "/bin/cat");
    ASSERT_TRUE(session);
    const auto first = attach_prompt_terminal(server, session->id);
    const auto second = attach_prompt_terminal(server, session->id);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.detach_client(second->client));
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {second->client}).value(),
              first->client);
    StockClientLifecycle::disconnect(server, second->client);
    const auto disconnected = AttachedClientSelection::resolve_terminal(server, {second->client});
    ASSERT_FALSE(disconnected);
    EXPECT_EQ(disconnected.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), first->client);
    ASSERT_TRUE(server.kill_session(session->id));
    EXPECT_FALSE(AttachedClientSelection::resolve_terminal(server, {first->client}));
}
/** @brief Keep same-read suffix keys behind queued opening, editing, and submitted commands. */
TEST(CommandPrompt, RoutesOwnedTerminalInputThroughItsCommandRoot) {
    Server server;
    const auto session = server.create_session("prompt-routing", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    const std::string input = "\x02:set-buffer -b accepted yes\r\x02%";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    /** @brief Advance actual terminal input without waiting for another descriptor event. */
    const auto route = [&](short events = 0) {
        return ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs->key_tables,
                                                     events, 0, TerminalKeyDecoder::Clock::now(),
                                                     &catalogs->stock_commands);
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    ASSERT_FALSE(queue->get().empty());
    EXPECT_FALSE(queue->get().waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_TRUE(queue->get().advance_one(server, &catalogs->stock_commands));
    EXPECT_TRUE(queue->get().waiting());
    EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_FALSE(server.read_paste_buffer("accepted"));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto resumed = queue->get().advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_FALSE(resumed->list_finished);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto submitted = queue->get().advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(submitted && submitted->outcome);
    EXPECT_TRUE(submitted->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("accepted"), "yes");
    EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_TRUE(queue->get().empty());
}

/** @brief A full originating queue still reports bad input and retains its caller and terminal
 * suffix. */
TEST(CommandPrompt, FullOriginQueuePreservesCallerAfterBadInput) {
    for (const bool clientless : {false, true}) {
        SCOPED_TRACE(clientless);
        Server server;
        const auto session = server.create_session("prompt-full", "/bin/cat");
        ASSERT_TRUE(session);
        const auto terminal = attach_prompt_terminal(server, session->id);
        const auto catalogs = build_server_api_catalogs();
        const auto external = StockClientLifecycle::accept(server);
        ASSERT_TRUE(terminal && catalogs && external);
        const auto parent = commands::CommandList::from_control_text(
            catalogs->stock_commands, "command-prompt; set-buffer -b caller retained");
        const auto filler = commands::CommandList::from_control_text(
            catalogs->stock_commands, "set-buffer -b unrelated later");
        ASSERT_TRUE(parent && filler);
        commands::CommandQueue queue;
        const auto root =
            queue.enqueue_observed(*parent, {clientless ? std::nullopt : std::optional{*external}},
                                   commands::CommandSource::submitted);
        ASSERT_TRUE(root);
        for (std::size_t index = parent->size(); index < commands::command_queue_item_limit;
             ++index)
            ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
        ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
        ASSERT_TRUE(queue.waiting());
        const std::string input = "missing-prompt-command\r\x02%";
        ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
                  static_cast<ssize_t>(input.size()));
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client,
                                                        catalogs->key_tables, POLLIN, 0),
                  ClientTerminalRouteOutcome::routed);
        const auto diagnostic = queue.advance_one(server, &catalogs->stock_commands);
        ASSERT_TRUE(diagnostic);
        ASSERT_TRUE(diagnostic->outcome);
        EXPECT_TRUE(diagnostic->outcome->output.empty());
        ASSERT_TRUE(ClientViewRefresh::queue_invalidated(server).empty());
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client,
                                                        catalogs->key_tables, 0, POLLOUT),
                  ClientTerminalRouteOutcome::routed);
        std::array<char, 8192> displayed{};
        const auto read = ::read(terminal->master.get(), displayed.data(), displayed.size());
        ASSERT_GT(read, 0);
        EXPECT_NE(
            std::string_view(displayed.data(), static_cast<std::size_t>(read)).find("unsupported"),
            std::string_view::npos);
        EXPECT_FALSE(diagnostic->list_finished);
        EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client,
                                                        catalogs->key_tables, 0, 0),
                  ClientTerminalRouteOutcome::routed);
        EXPECT_EQ(server.panes(session->window)->size(), 1U);
        const auto caller = queue.advance_one(server, &catalogs->stock_commands);
        ASSERT_TRUE(caller && caller->outcome);
        EXPECT_TRUE(caller->list_finished);
        EXPECT_EQ(*server.read_paste_buffer("caller"), "retained");
        EXPECT_FALSE(server.read_paste_buffer("unrelated"));
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client,
                                                        catalogs->key_tables, 0, 0),
                  ClientTerminalRouteOutcome::routed);
        EXPECT_EQ(server.panes(session->window)->size(), 2U);
        EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
        EXPECT_FALSE(queue.empty());
    }
}

/** @brief Observe the exact prompt root through earlier waiting work and waiting descendants. */
TEST(CommandPrompt, WaitingRootsRetainInputWhileOtherQueuesProgress) {
    Server server;
    const auto session = server.create_session("prompt-wait", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    auto &queue = own->get();
    const auto earlier =
        commands::CommandList::from_control_text(catalogs->stock_commands, "wait-for opening");
    ASSERT_TRUE(earlier);
    ASSERT_TRUE(queue.enqueue(*earlier, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    const std::string input = "\x02:wait-for released; set-buffer -b waited yes\r\x02%";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    /** @brief Route retained bytes through the actual terminal and immutable command catalog. */
    const auto route = [&](short events = 0) {
        return ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs->key_tables,
                                                     events, 0, TerminalKeyDecoder::Clock::now(),
                                                     &catalogs->stock_commands);
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    commands::CommandQueue other;
    const auto open =
        commands::CommandList::from_control_text(catalogs->stock_commands, "wait-for -S opening");
    ASSERT_TRUE(open);
    ASSERT_TRUE(other.enqueue(*open, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    const auto prior_finished = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(prior_finished && prior_finished->list_finished);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    EXPECT_TRUE(queue.waiting());
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    EXPECT_FALSE(server.read_paste_buffer("waited"));
    const auto release = commands::CommandList::from_control_text(
        catalogs->stock_commands, "set-buffer -b concurrent yes; wait-for -S released");
    ASSERT_TRUE(release);
    ASSERT_TRUE(other.enqueue(*release, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    EXPECT_EQ(*server.read_paste_buffer("concurrent"), "yes");
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto completed = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(completed && completed->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("waited"), "yes");
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    EXPECT_TRUE(queue.empty());
}

/** @brief Capture the selected terminal's target without fabricating an invoking client identity.
 */
TEST(CommandPrompt, CapturesTargetWithoutChangingClientlessOrigin) {
    Server server;
    const auto session = server.create_session("captured", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto parent =
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt");
    ASSERT_TRUE(parent);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    const auto other = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(other);
    const std::string input = "new-window -d -n retained /bin/cat; attach-session -t other\r";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs->key_tables,
                                                    POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    SessionActivity::record(server, other->id);
    ASSERT_TRUE(queue.advance_one(server, &catalogs->stock_commands));
    const auto created = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(created && created->outcome);
    EXPECT_EQ(server.window_links(session->id)->size(), 2U);
    EXPECT_EQ(server.window_links(other->id)->size(), 1U);
    const auto attach = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(attach);
    ASSERT_FALSE(attach->outcome);
    EXPECT_EQ(attach->outcome.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(attach->list_finished);
    EXPECT_EQ(server.clients().front().session, session->id);
}

/** @brief Incomplete editor keys advertise a decoder deadline without forcing another routing turn.
 */
TEST(CommandPrompt, IncompleteEditorKeysAwaitTheirDeadline) {
    using namespace std::chrono_literals;
    Server server;
    const auto session = server.create_session("prompt-escape", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    const auto prompt =
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt");
    ASSERT_TRUE(queue && prompt);
    ASSERT_TRUE(
        queue->get().enqueue(*prompt, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue->get().advance_one(server, &catalogs->stock_commands));
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    ASSERT_EQ(::write(terminal->master.get(), "\x1b", 1), 1);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs->key_tables,
                                                    POLLIN, 0, start),
              ClientTerminalRouteOutcome::routed);
    auto route = ClientTerminalRouting::capture(server).front();
    EXPECT_FALSE(route.key_routing_deferred);
    EXPECT_EQ(route.key_deadline, start + 10ms);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, catalogs->key_tables,
                                                    0, 0, start + 10ms),
              ClientTerminalRouteOutcome::routed);
    route = ClientTerminalRouting::capture(server).front();
    EXPECT_FALSE(route.key_routing_deferred);
    EXPECT_FALSE(route.key_deadline);
    const auto cancelled = queue->get().advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(cancelled && cancelled->outcome);
    EXPECT_TRUE(cancelled->list_finished);
    EXPECT_TRUE(queue->get().empty());
    EXPECT_FALSE(server.pane_pty_write_pending(session->pane));
}

/** @brief Reject undeclared command-prompt forms before creating or replacing an editor. */
TEST(CommandPrompt, DeclaresOnlyDefaultPromptSyntax) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    EXPECT_TRUE(catalogs->key_tables.contains("prefix", key_table::KeyCode{':'}));
    EXPECT_TRUE(
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt"));
    for (const auto text :
         {"command-prompt -b", "command-prompt -t 1", "command-prompt template"}) {
        const auto list = commands::CommandList::from_control_text(catalogs->stock_commands, text);
        ASSERT_FALSE(list);
        EXPECT_EQ(list.error().code, TmuxErrorCode::unsupported);
    }
}
/** @brief Command output emits mode transitions once, including effects before a parser failure. */
TEST(HookEvents, CommandOutputNotifiesModeChangesWithoutRepeatingOnAppend) {
    Server server;
    const auto session = server.create_session("view-events", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = attach_prompt_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    auto &queue = ServerCommandQueue::borrow(server);
    while (!queue.empty())
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{"first\n", commands::ClientContinuation::unchanged}));
    const auto entered = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(entered && entered->hook);
    EXPECT_EQ(entered->hook->description.name, "pane-mode-changed");
    EXPECT_EQ(std::get<PaneHookSubject>(entered->hook->subject).id, session->pane);
    ASSERT_TRUE(queue.empty());
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{"second\n", commands::ClientContinuation::unchanged}));
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(server.cancel_copy_mode(session->pane));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    while (!queue.empty())
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{std::string(65537, 'x'),
                                 commands::ClientContinuation::unchanged}));
    EXPECT_TRUE(queue.empty());
    EXPECT_TRUE(std::holds_alternative<ProgramHistorySource>(
        server.copy_mode(session->pane)->mode->source));
    std::string queries;
    for (unsigned index = 0; index != 15000; ++index)
        queries += "\x1b[6n";
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{std::move(queries), commands::ClientContinuation::unchanged}));
    const auto replaced = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(replaced && replaced->hook);
    EXPECT_EQ(replaced->hook->description.name, "pane-mode-changed");
    EXPECT_TRUE(queue.empty());
    const auto view = server.copy_mode(session->pane);
    ASSERT_TRUE(view && view->mode);
    EXPECT_FALSE(std::get<CommandOutputSource>(view->mode->source).complete);
    ASSERT_TRUE(server.kill_session(session->id));
    const auto cleared = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(cleared && cleared->hook);
    ASSERT_EQ(cleared->hook->description.name, "pane-mode-changed");
    EXPECT_EQ(std::get<PaneHookSubject>(cleared->hook->subject).id, session->pane);
    const auto closed = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(closed && closed->hook);
    EXPECT_EQ(closed->hook->description.name, "session-closed");
    EXPECT_TRUE(queue.empty());
}
} // namespace tmux_cxx
