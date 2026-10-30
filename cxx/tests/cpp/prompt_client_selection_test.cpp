#include "client/attached_client_selection.hpp"
#include "client/client_key_input.hpp"
#include "client/operations/open_client_prompt.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "key_table/server_key_tables.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_activity.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <utility>

namespace tmux_cxx {
/** @brief Retain prompt input through editor disposal until the exact owning command root retires.
 */
TEST(OpenClientPrompt, PreservesRootOwnershipAcrossEditors) {
    Server server;
    const auto session = server.create_session("prompt-owner", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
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
    const auto terminal = test::attach_terminal(server, session->id);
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
    const auto terminal = test::attach_terminal(server, session->id);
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
    const auto first = test::attach_terminal(server, first_session->id);
    const auto second = test::attach_terminal(server, second_session->id);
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
    const auto first = test::attach_terminal(server, first_session->id);
    const auto second = test::attach_terminal(server, first_session->id);
    const auto third = test::attach_terminal(server, second_session->id);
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
    ASSERT_EQ(input
                  .route_pending(server, first->client, selection, *prefixes, 0,
                                 ServerKeyTables::borrow(server))
                  .value(),
              key_table::KeyBindingEffect::client_selection_unchanged);
    EXPECT_EQ(AttachedClientSelection::resolve_terminal(server, {}).value(), third->client);
    ASSERT_EQ(input
                  .route_pending(server, first->client, selection, *prefixes, 1,
                                 ServerKeyTables::borrow(server))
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
    const auto first = test::attach_terminal(server, session->id);
    const auto second = test::attach_terminal(server, session->id);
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
} // namespace tmux_cxx
