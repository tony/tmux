#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "pane/pane_output_reader.hpp"
#include "pane/pane_program_input.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_activity.hpp"
#include "support/control_client.hpp"
#include "support/pane_output.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <string>

namespace tmux_cxx {
/** @brief Explicit pane targets use their session's prefixes through the actual copy-mode table. */
TEST(SendPrefixCommand, UsesTargetSessionPrefixesInCopyMode) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto source = server.create_session("prefix-target", "printf abcd; exec /bin/cat");
    const auto other = server.create_session("prefix-origin", "/bin/cat");
    ASSERT_TRUE(source && other);
    ASSERT_TRUE(test::await_pane_output(server, source->pane, "abcd"));
    ASSERT_TRUE(server.set_session_option(source->id, "prefix", "C-a"));
    ASSERT_TRUE(server.set_session_option(source->id, "prefix2", "C-f"));
    ASSERT_TRUE(server.set_session_option(other->id, "prefix", "q"));
    ASSERT_TRUE(server.set_window_option(WindowOptionTarget{source->window}, "mode-keys", "emacs"));
    const auto client = test::attached_control_client(server, other->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.enter_copy_mode(source->pane));
    const auto target = "%" + std::to_string(source->pane.value);
    const auto list = commands::CommandList::from_control_text(
        catalog, "send-prefix -t " + target + "; send-keys -X -t " + target +
                     " begin-selection; send-prefix -2 -t " + target + "; send-keys -X -t " +
                     target + " copy-selection-no-clear");
    ASSERT_TRUE(list) << list.error().message;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {*client}, commands::CommandSource::submitted));
    unsigned steps = 0;
    for (; !queue.empty() && steps < 8; ++steps) {
        const auto event = queue.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
    }
    EXPECT_EQ(steps, 6U);
    EXPECT_TRUE(queue.empty());
    const auto buffers = server.paste_buffers();
    ASSERT_TRUE(buffers && buffers->size() == 1);
    EXPECT_EQ(server.read_paste_buffer(buffers->front().name), "a");
    const auto mode = server.copy_mode(source->pane);
    ASSERT_TRUE(mode && mode->mode);
    EXPECT_FALSE(server.read_pane_text(source->pane)->input_pending);
    EXPECT_EQ(server.clients().front().session, other->id);
}

/** @brief Clientless copy keys retain their root and queued membership through inserted actions. */
TEST(SendPrefixCommand, ClientlessCopyKeysRetainQueuedMembership) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto source = server.create_session("prefix-source", "/bin/cat");
    const auto other = server.create_session("prefix-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    ASSERT_TRUE(shared);
    ASSERT_TRUE(server.set_session_option(source->id, "prefix", "None"));
    ASSERT_TRUE(server.set_session_option(other->id, "prefix", "q"));
    ASSERT_TRUE(server.set_window_option(WindowOptionTarget{source->window}, "mode-keys", "vi"));
    ASSERT_TRUE(server.enter_copy_mode(source->pane));
    const auto list = commands::CommandList::from_control_text(
        catalog, "send-prefix; display-message -p '#{session_name}:#{window_index}'");
    ASSERT_TRUE(list) << list.error().message;
    commands::CommandQueue queue;
    const auto root = queue.enqueue_observed(
        *list,
        {std::nullopt,
         commands::CommandTarget{other->id, shared->id, source->window, source->pane}},
        commands::CommandSource::submitted);
    ASSERT_TRUE(root);
    const auto sent = queue.advance_one(server, &catalog);
    ASSERT_TRUE(sent && sent->outcome);
    EXPECT_TRUE(server.copy_mode(source->pane)->mode);
    EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
    const auto action = queue.advance_one(server, &catalog);
    ASSERT_TRUE(action && action->outcome);
    EXPECT_EQ(action->kind, commands::CommandQueueEventKind::fired);
    EXPECT_FALSE(server.copy_mode(source->pane)->mode);
    EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
    const auto displayed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(displayed && displayed->outcome);
    EXPECT_EQ(displayed->outcome->output, "prefix-other:7\n");
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
}

/** @brief Explicit shared panes choose the most active containing session, even when another
 * session owns the invoking client. */
TEST(SendPrefixCommand, ExplicitSharedPaneUsesSessionActivity) {
    Server server;
    const auto source = server.create_session("prefix-source", "/bin/cat");
    const auto other = server.create_session("prefix-recent", "/bin/cat");
    ASSERT_TRUE(source && other);
    ASSERT_TRUE(server.link_window(source->window, other->id, 7));
    const auto client = test::attached_control_client(server, source->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.set_session_option(source->id, "prefix", "None"));
    ASSERT_TRUE(server.set_session_option(other->id, "prefix", "q"));
    SessionActivity::record(server, other->id);
    ASSERT_TRUE(server.enter_copy_mode(source->pane));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "send-prefix -t %" + std::to_string(source->pane.value));
    ASSERT_TRUE(list) << list.error().message;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {*client}, commands::CommandSource::submitted));
    const auto event = queue.advance_one(server, &catalog);
    ASSERT_TRUE(event && event->outcome);
    EXPECT_TRUE(server.copy_mode(source->pane)->mode);
    EXPECT_FALSE(event->list_finished);
    const auto action = queue.advance_one(server, &catalog);
    ASSERT_TRUE(action && action->outcome);
    EXPECT_TRUE(action->list_finished);
    EXPECT_FALSE(server.copy_mode(source->pane)->mode);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.clients().front().session, source->id);
}

/** @brief A waiting prefix retains its original byte and pane while other commands, options,
 * selection, and copy mode advance. */
TEST(SendPrefixCommand, BackpressureRetainsOriginalByteAndPane) {
    Server server;
    const auto source =
        server.create_session("prefix-wait", "stty raw -echo; printf prefix-ready; exec /bin/cat");
    ASSERT_TRUE(source);
    ASSERT_TRUE(test::await_pane_output(server, source->pane, "prefix-ready"));
    const auto initial_output = PaneOutputReader::tail(server, source->pane);
    ASSERT_TRUE(initial_output);
    const auto other =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.select_pane(source->pane));
    ASSERT_TRUE(server.set_session_option(source->id, "prefix", "p"));
    constexpr std::string_view marker = "prefill-drained:";
    std::string prefill(PaneProgramInput::byte_limit, 'x');
    prefill.replace(prefill.size() - marker.size(), marker.size(), marker);
    ASSERT_TRUE(server.set_paste_buffer("prefill", prefill));
    ASSERT_TRUE(server.paste_buffer_into_pane("prefill", source->pane));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "send-prefix; set-buffer -b finished yes");
    ASSERT_TRUE(list) << list.error().message;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto event = queue.advance_one(server, &catalog);
    ASSERT_TRUE(event && event->outcome);
    ASSERT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.advance_one(server, &catalog));
    EXPECT_FALSE(server.read_paste_buffer("finished"));
    ASSERT_TRUE(server.set_session_option(source->id, "prefix", "q"));
    ASSERT_TRUE(server.select_pane(other->id));
    ASSERT_TRUE(server.enter_copy_mode(source->pane));
    EXPECT_EQ(test::read_pane_output_bytes(server, *initial_output, prefill.size()), prefill);
    const auto prefix_output = PaneOutputReader::tail(server, source->pane);
    ASSERT_TRUE(prefix_output);
    const auto resumed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_EQ(resumed->kind, commands::CommandQueueEventKind::resumed);
    const auto finished = queue.advance_one(server, &catalog);
    ASSERT_TRUE(finished && finished->outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.read_paste_buffer("finished"), "yes");
    EXPECT_EQ(test::read_pane_output_bytes(server, *prefix_output, 1), "p");
    EXPECT_TRUE(server.copy_mode(source->pane)->mode);
    EXPECT_FALSE(server.read_pane_text(other->id)->input_pending);
}

/** @brief Disabled and unbound prefixes preserve mode state; malformed syntax and missing panes
 * reject before effects. */
TEST(SendPrefixCommand, NoopPrefixesAndInvalidRequestsPreserveState) {
    Server server;
    const auto session = server.create_session("prefix-noop", "/bin/cat");
    ASSERT_TRUE(session);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    ASSERT_TRUE(server.set_session_option(session->id, "prefix", "None"));
    ASSERT_TRUE(server.set_session_option(session->id, "prefix2", "z"));
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    const auto before = server.copy_mode(session->pane);
    ASSERT_TRUE(before && before->mode);
    const auto target = "%" + std::to_string(session->pane.value);
    const auto list =
        commands::CommandList::from_control_text(catalog, "send-prefix; send-prefix -22t" + target);
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    for (unsigned step = 0; step < 2; ++step) {
        const auto event = queue.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
    }
    for (const auto text :
         {"send-prefix -l", "send-prefix -t", "send-prefix -t invalid", "send-prefix extra"}) {
        const auto rejected = commands::CommandList::from_control_text(catalog, text);
        ASSERT_FALSE(rejected) << text;
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    }
    const auto missing =
        commands::CommandList::from_control_text(catalog, "send-prefix -t %999999");
    ASSERT_TRUE(missing);
    ASSERT_TRUE(queue.enqueue(*missing, {}, commands::CommandSource::submitted));
    const auto rejected = queue.advance_one(server, &catalog);
    ASSERT_TRUE(rejected && !rejected->outcome);
    EXPECT_EQ(rejected->outcome.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.copy_mode(session->pane)->display_revision, before->display_revision);
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);
}

/** @brief Cancellation or destination loss discards a waiting prefix; wrong-server resumption
 * cannot write to a colliding pane identity. */
TEST(SendPrefixCommand, WaitingPrefixHonorsCancellationAndDestinationFailure) {
    for (const std::string_view failure : {"cancel", "removed", "closed", "wrong-server"}) {
        SCOPED_TRACE(failure);
        Server server;
        const auto session =
            server.create_session("prefix-failure", failure == "closed" ? "/bin/true" : "/bin/cat");
        ASSERT_TRUE(session);
        ASSERT_TRUE(
            server.set_paste_buffer("full", std::string(PaneProgramInput::byte_limit, 'x')));
        ASSERT_TRUE(server.paste_buffer_into_pane("full", session->pane));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog, "send-prefix; set-buffer -b skipped yes");
        const auto later =
            commands::CommandList::from_control_text(catalog, "set-buffer -b later yes");
        ASSERT_TRUE(list && later);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
        ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
        const auto started = queue.advance_one(server, &catalog);
        ASSERT_TRUE(started && started->outcome);
        ASSERT_TRUE(queue.waiting());
        if (failure == "cancel") {
            queue.clear();
            EXPECT_TRUE(queue.empty());
            EXPECT_FALSE(queue.advance_one(server, &catalog));
            EXPECT_FALSE(server.read_paste_buffer("skipped"));
            continue;
        }
        Server other;
        const auto unrelated = other.create_session("prefix-unrelated", "/bin/cat");
        ASSERT_TRUE(unrelated);
        ASSERT_EQ(unrelated->pane, session->pane);
        auto expected = TmuxErrorCode::wrong_server;
        if (failure == "removed") {
            ASSERT_TRUE(server.kill_session(session->id));
            expected = TmuxErrorCode::not_found;
        } else if (failure == "closed") {
            ASSERT_TRUE(test::await_pane_pty_close(server, session->pane));
            expected = TmuxErrorCode::closed;
        }
        const auto resumed =
            queue.advance_one(failure == "wrong-server" ? other : server, &catalog);
        ASSERT_TRUE(resumed && !resumed->outcome);
        EXPECT_EQ(resumed->outcome.error().code, expected);
        EXPECT_FALSE(server.read_paste_buffer("skipped"));
        EXPECT_FALSE(other.read_paste_buffer("skipped"));
        const auto continued = queue.advance_one(server, &catalog);
        ASSERT_TRUE(continued && continued->outcome);
        EXPECT_EQ(server.read_paste_buffer("later"), "yes");
        EXPECT_TRUE(queue.empty());
        EXPECT_FALSE(other.read_pane_text(unrelated->pane)->input_pending);
    }
}
} // namespace tmux_cxx
