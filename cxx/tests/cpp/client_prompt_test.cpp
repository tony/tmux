#include "client/client.hpp"
#include "client/client_prompt.hpp"
#include "client/client_status_line.hpp"
#include "client/prompt_history.hpp"

#include <gtest/gtest.h>

namespace tmux_cxx {
namespace {
using key_table::KeyCode;
using key_table::KeyModifier;
} // namespace

/** @brief Preserve Unicode diagnostics while replacing invalid bytes and bounding status storage.
 */
TEST(ClientStatus, ErrorMessagesRemainLiteralAndBounded) {
    ClientStatus status;
    ASSERT_TRUE(
        status.show_error({TmuxErrorCode::invalid_argument, "bad \xc3\xa9\xff\x1b", "prompt"}));
    const auto message = status.snapshot();
    EXPECT_EQ(std::get<ClientMessage>(message.content).text, "prompt: bad \xc3\xa9?\x1b");
    const auto line = compose_client_status_line(message, 40);
    ASSERT_TRUE(line);
    EXPECT_EQ(line->text, "prompt: bad \xc3\xa9?^[");
    ASSERT_TRUE(status.show_error(
        {TmuxErrorCode::io, std::string(client_message_byte_limit - 1, 'x') + "\xc3\xa9"}));
    EXPECT_EQ(std::get<ClientMessage>(status.snapshot().content).text.size(),
              client_message_byte_limit - 1);
}

/** @brief Client lifetime revisions survive prompt replacement and rejected messages preserve the
 * visible owner. */
TEST(ClientStatus, OwnsPromptAndMessageFreshness) {
    Client client(ClientId{1}, 1);
    Client other(ClientId{2}, 1);
    PromptHistory history;
    ASSERT_TRUE(client.status.show_message("message").value());
    const auto message = client.status.snapshot();
    ASSERT_TRUE(std::holds_alternative<ClientMessage>(message.content));
    EXPECT_FALSE(client.status.show_message("message").value());
    EXPECT_EQ(client.status.snapshot().revision, message.revision);
    for (const auto &invalid : {std::string(4097, 'x'), std::string("\xed\xa0\x80")}) {
        EXPECT_FALSE(client.status.show_message(invalid));
        EXPECT_EQ(client.status.snapshot().revision, message.revision);
    }
    auto lease = client.status.begin_prompt({ClientId{1}});
    ASSERT_TRUE(lease);
    ASSERT_TRUE(*lease);
    const auto opened = client.status.snapshot();
    ASSERT_TRUE(std::holds_alternative<ClientPromptSnapshot>(opened.content));
    EXPECT_GT(opened.revision, message.revision);
    const auto duplicate = client.status.begin_prompt({});
    ASSERT_TRUE(duplicate);
    EXPECT_FALSE(*duplicate);
    ASSERT_EQ(client.status.handle_prompt_key({'x'}, history).value(), PromptKeyResult::changed);
    ASSERT_TRUE(client.status.show_message("overlay").value());
    ASSERT_TRUE(std::holds_alternative<ClientMessage>(client.status.snapshot().content));
    ASSERT_TRUE(client.status.clear_message());
    EXPECT_EQ(std::get<ClientPromptSnapshot>(client.status.snapshot().content).text, "x");
    const auto previous = client.status.snapshot();
    ASSERT_TRUE(client.status.clear_prompt());
    lease = client.status.begin_prompt({});
    ASSERT_TRUE(lease);
    ASSERT_TRUE(*lease);
    EXPECT_GT(client.status.snapshot().revision, previous.revision);
    EXPECT_TRUE(std::get<ClientPromptSnapshot>(client.status.snapshot().content).text.empty());
    EXPECT_FALSE(other.status.snapshot().active());
    EXPECT_FALSE(other.status.handle_prompt_key({'x'}, history));
}

/** @brief Literal status composition rejects malformed UTF-8 and cursors inside a scalar. */
TEST(ClientStatus, RejectsInvalidLiteralSnapshots) {
    for (const auto &prompt :
         {ClientPromptSnapshot{":", "你", 1}, ClientPromptSnapshot{":", "x", 2},
          ClientPromptSnapshot{":", "\xc0\xaf", 0}}) {
        const auto line = compose_client_status_line({1, prompt}, 8);
        ASSERT_FALSE(line);
        EXPECT_EQ(line.error().code, TmuxErrorCode::invalid_argument);
    }
    EXPECT_FALSE(compose_client_status_line({1, ClientMessage{"\xff"}}, 8));
    EXPECT_FALSE(compose_client_status_line({1, ClientPromptSnapshot{":", "", 0}}, 0));
}

/** @brief Editing moves and erases whole UTF-8 scalars without changing captured target values. */
TEST(ClientPrompt, ScalarEditingPreservesCapturedContext) {
    commands::CommandContext context{ClientId{9}, commands::CommandTarget{{1}, {2}, {3}, {4}}, 2};
    ClientPrompt prompt(context);
    context.current->pane = PaneId{5};
    PromptHistory history;
    for (const auto key : {KeyCode{U'你'}, KeyCode{U'é'}, KeyCode{U'\u0301'}}) {
        ASSERT_EQ(prompt.handle_key(key, history).value(), PromptKeyResult::changed);
    }
    EXPECT_EQ(prompt.snapshot().cursor, 7U);
    ASSERT_EQ(prompt.handle_key(key_table::control_key('b'), history).value(),
              PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().cursor, 5U);
    ASSERT_EQ(prompt.handle_key(key_table::delete_key, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().text, "你é");
    ASSERT_EQ(prompt.handle_key({0x7f}, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().text, "你");
    ASSERT_EQ(prompt.handle_key(key_table::home_key, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(prompt.handle_key(key_table::right_key, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().cursor, 3U);
    ASSERT_EQ(prompt.handle_key({'x'}, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(prompt.handle_key(key_table::left_key, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(prompt.handle_key(key_table::control_key('u'), history).value(),
              PromptKeyResult::changed);
    EXPECT_TRUE(prompt.snapshot().text.empty());
    EXPECT_EQ(prompt.snapshot().cursor, 0U);
    EXPECT_EQ(prompt.context().client, ClientId{9});
    ASSERT_TRUE(prompt.context().current);
    EXPECT_EQ(prompt.context().current->pane, PaneId{4});
    EXPECT_EQ(prompt.context().source_depth, 2U);
}

/** @brief Unsupported keys leave editing unchanged and a completed prompt cannot submit twice. */
TEST(ClientPrompt, IgnoresUnsupportedKeysAndCompletesOnce) {
    PromptHistory history;
    ClientPrompt prompt({});
    for (const auto key : {KeyCode{'x', KeyModifier::meta}, KeyCode{'x', KeyModifier::control},
                           key_table::page_up_key, KeyCode{0x85}, KeyCode{0}}) {
        ASSERT_EQ(prompt.handle_key(key, history).value(), PromptKeyResult::unchanged);
    }
    ASSERT_EQ(prompt.handle_key({'x'}, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(prompt.handle_key({'\r'}, history).value(), PromptKeyResult::accepted);
    ASSERT_EQ(prompt.handle_key({'\r'}, history).value(), PromptKeyResult::unchanged);
    ASSERT_EQ(prompt.handle_key({'y'}, history).value(), PromptKeyResult::unchanged);
    EXPECT_EQ(prompt.snapshot().text, "x");
    EXPECT_EQ(history.size(), 1U);

    for (const auto key :
         {key_table::escape_key, key_table::control_key('c'), key_table::control_key('g')}) {
        ClientPrompt cancelled({});
        ASSERT_TRUE(cancelled.handle_key({'y'}, history));
        ASSERT_EQ(cancelled.handle_key(key, history).value(), PromptKeyResult::cancelled);
        ASSERT_EQ(cancelled.handle_key({'\n'}, history).value(), PromptKeyResult::unchanged);
    }
    ClientPrompt empty({});
    ASSERT_EQ(empty.handle_key({'\n'}, history).value(), PromptKeyResult::accepted);
    EXPECT_EQ(history.size(), 1U);
}

/** @brief Capacity rejection preserves text and cursor so subsequent deletion can repair the edit.
 */
TEST(ClientPrompt, FullCommandCanBeRepairedAfterRejectedInsertion) {
    PromptHistory history;
    ASSERT_TRUE(history.record(std::string(65536, 'a')));
    ClientPrompt prompt({});
    ASSERT_EQ(prompt.handle_key(key_table::up_key, history).value(), PromptKeyResult::changed);
    auto rejected = prompt.handle_key({U'你'}, history);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(prompt.snapshot().text.size(), 65536U);
    EXPECT_EQ(prompt.snapshot().cursor, 65536U);
    for (unsigned index = 0; index < 3; ++index) {
        ASSERT_EQ(prompt.handle_key(key_table::control_key('h'), history).value(),
                  PromptKeyResult::changed);
    }
    ASSERT_EQ(prompt.handle_key({U'你'}, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().text.size(), 65536U);
    EXPECT_TRUE(prompt.snapshot().text.ends_with("你"));
    rejected = prompt.handle_key({0xd800}, history);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(prompt.snapshot().cursor, 65536U);
}

/** @brief Recall owns copied text while each prompt navigates the shared newest-first history. */
TEST(ClientPrompt, SharedRecallDoesNotBorrowOrOverwriteOtherEdits) {
    PromptHistory history;
    ASSERT_TRUE(history.record("first"));
    ASSERT_TRUE(history.record("second"));
    ClientPrompt first({});
    ClientPrompt second({});
    ASSERT_EQ(second.handle_key({'x'}, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(second.handle_key(key_table::down_key, history).value(), PromptKeyResult::changed);
    EXPECT_TRUE(second.snapshot().text.empty());
    ASSERT_EQ(first.handle_key(key_table::up_key, history).value(), PromptKeyResult::changed);
    ASSERT_TRUE(history.record("third"));
    EXPECT_EQ(first.snapshot().text, "second");
    ASSERT_EQ(second.handle_key(key_table::up_key, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(second.snapshot().text, "third");
    ASSERT_EQ(second.handle_key(key_table::control_key('p'), history).value(),
              PromptKeyResult::changed);
    EXPECT_EQ(second.snapshot().text, "second");
    ASSERT_EQ(second.handle_key(key_table::control_key('n'), history).value(),
              PromptKeyResult::changed);
    ASSERT_EQ(second.handle_key(key_table::down_key, history).value(), PromptKeyResult::changed);
    EXPECT_TRUE(second.snapshot().text.empty());
    ASSERT_EQ(second.handle_key(key_table::down_key, history).value(), PromptKeyResult::unchanged);
    EXPECT_EQ(first.snapshot().text, "second");
}

/** @brief History shrinking behind a live prompt cannot trap its recall cursor outside retained
 * entries. */
TEST(ClientPrompt, RecallCanMoveAfterSharedByteEviction) {
    PromptHistory history;
    for (unsigned index = 0; index < 100; ++index) {
        ASSERT_TRUE(history.record(std::to_string(index)));
    }
    ClientPrompt prompt({});
    for (unsigned index = 0; index < 100; ++index) {
        ASSERT_EQ(prompt.handle_key(key_table::up_key, history).value(), PromptKeyResult::changed);
    }
    EXPECT_EQ(prompt.snapshot().text, "0");
    for (char letter = 'a'; letter <= 'q'; ++letter) {
        ASSERT_TRUE(history.record(std::string(65536, letter)));
    }
    EXPECT_EQ(prompt.snapshot().text, "0");
    ASSERT_EQ(prompt.handle_key(key_table::down_key, history).value(), PromptKeyResult::changed);
    EXPECT_EQ(prompt.snapshot().text, std::string(65536, 'c'));
}

/** @brief Count eviction removes oldest entries while suppressing only consecutive duplicates. */
TEST(PromptHistory, CountsAcceptedNonemptyLinesAndPreservesCopies) {
    PromptHistory history;
    EXPECT_FALSE(history.record("").value());
    ASSERT_TRUE(history.record("0").value());
    EXPECT_FALSE(history.record("0").value());
    const auto recalled = history.recall(0);
    for (unsigned index = 1; index <= 100; ++index) {
        ASSERT_TRUE(history.record(std::to_string(index)).value());
    }
    EXPECT_EQ(history.size(), 100U);
    EXPECT_EQ(history.recall(99), "1");
    EXPECT_EQ(history.recall(0), "100");
    EXPECT_FALSE(history.recall(100));
    EXPECT_EQ(recalled, "0");
    ASSERT_TRUE(history.record("99").value());
    EXPECT_EQ(history.recall(0), "99");
}

/** @brief Byte eviction and rejected malformed or oversized lines preserve valid recalled values.
 */
TEST(PromptHistory, BoundsBytesAndRejectsInvalidRecordsAtomically) {
    PromptHistory history;
    ASSERT_TRUE(history.record(std::string(65536, 'a')));
    const auto recalled = history.recall(0);
    for (char letter = 'b'; letter <= 'q'; ++letter) {
        ASSERT_TRUE(history.record(std::string(65536, letter)));
    }
    EXPECT_EQ(history.size(), 16U);
    EXPECT_EQ(history.recall(15), std::string(65536, 'b'));
    EXPECT_EQ(recalled, std::string(65536, 'a'));
    for (const auto &invalid : {std::string("\xc0\xaf"), std::string(65537, 'x')}) {
        const auto rejected = history.record(invalid);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    }
    EXPECT_EQ(history.size(), 16U);
    EXPECT_EQ(history.recall(0), std::string(65536, 'q'));
}
} // namespace tmux_cxx
