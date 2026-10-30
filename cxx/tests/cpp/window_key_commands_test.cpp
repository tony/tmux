#include "client/client_command_queue.hpp"
#include "client/client_terminal_routing.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <poll.h>
#include <string>
#include <unistd.h>

namespace tmux_cxx {
namespace {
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
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ServerApiCatalogs::borrow(server);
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
        return ClientTerminalRouting::route_ready_io(server, terminal->client, events, 0,
                                                     TerminalKeyDecoder::Clock::now());
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    ASSERT_FALSE(queue->get().empty());
    EXPECT_EQ(server.sessions().front().link, session->link);
    const auto selected = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(selected && selected->outcome);
    EXPECT_EQ(server.sessions().front().link, second->id);
    const auto arguments = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(arguments && arguments->outcome);
    EXPECT_EQ(arguments->outcome->output, key == '7' ? "-t :=7\n" : "\n");
    const auto hook = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(hook && hook->outcome && queue->get().waiting());
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 1U);
    ASSERT_TRUE(server.set_paste_buffer("independent", "responsive"));
    ASSERT_TRUE(server.signal_wait_channel("key-release"));
    ASSERT_TRUE(test::next_command_event(queue->get(), server));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 1U);
    const auto finished = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(finished && finished->outcome && finished->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("hook-finished"), "yes");
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(server.panes(second->window)->size(), 2U);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(second->window)->size(), 2U);
    EXPECT_TRUE(queue->get().empty());
}

INSTANTIATE_TEST_SUITE_P(WindowSelection, ClientKeyCommands, ::testing::Values('n', 'p', '7'),
                         window_key_case_name);

} // namespace tmux_cxx
