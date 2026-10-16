#include "client/client_status.hpp"
#include "client/prompt_history.hpp"

#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Accepted edits transfer captured text and targets once without cancelling a later prompt.
 */
TEST(PromptEdit, TransfersOneSubmissionAndPreservesReplacement) {
    ClientStatus status;
    PromptHistory history;
    commands::CommandContext context{ClientId{1}, commands::CommandTarget{{2}, {3}, {4}, {5}}, 2};
    auto opened = status.begin_prompt(context);
    ASSERT_TRUE(opened);
    ASSERT_TRUE(*opened);
    EXPECT_FALSE((*opened)->take().value());
    context.current->pane = PaneId{6};
    ASSERT_EQ(status.handle_prompt_key({'x'}, history).value(), PromptKeyResult::changed);
    ASSERT_EQ(status.handle_prompt_key({'\r'}, history).value(), PromptKeyResult::accepted);
    EXPECT_FALSE(status.has_prompt());
    EXPECT_FALSE(status.snapshot().active());
    auto decision = (*opened)->take();
    ASSERT_TRUE(decision);
    ASSERT_TRUE(*decision);
    const auto *submission = std::get_if<PromptSubmission>(&**decision);
    ASSERT_NE(submission, nullptr);
    EXPECT_EQ(submission->text, "x");
    EXPECT_EQ(submission->context.client, ClientId{1});
    ASSERT_TRUE(submission->context.current);
    EXPECT_EQ(submission->context.current->pane, PaneId{5});
    EXPECT_EQ(submission->context.source_depth, 2U);
    EXPECT_EQ(history.size(), 1U);
    const auto repeated = (*opened)->take();
    ASSERT_FALSE(repeated);
    EXPECT_EQ(repeated.error().code, TmuxErrorCode::invalid_argument);

    auto replacement = status.begin_prompt({});
    ASSERT_TRUE(replacement);
    ASSERT_TRUE(*replacement);
    opened->reset();
    EXPECT_TRUE(status.has_prompt());
    EXPECT_FALSE((*replacement)->take().value());
    ASSERT_EQ(status.handle_prompt_key({'\r'}, history).value(), PromptKeyResult::accepted);
    auto empty = (*replacement)->take().value();
    ASSERT_TRUE(empty);
    ASSERT_TRUE(std::holds_alternative<PromptSubmission>(*empty));
    EXPECT_TRUE(std::get<PromptSubmission>(*empty).text.empty());
    EXPECT_EQ(history.size(), 1U);
}

/** @brief Move ownership and destruction close only the leased editor while preserving overlaid
 * messages. */
TEST(PromptEdit, OwnsCancellationWithoutDuplicatingEditors) {
    ClientStatus first;
    ClientStatus second;
    PromptHistory history;
    auto opened = first.begin_prompt({});
    ASSERT_TRUE(opened);
    ASSERT_TRUE(*opened);
    ASSERT_EQ(first.handle_prompt_key({'a'}, history).value(), PromptKeyResult::changed);
    const auto before = first.snapshot();
    auto duplicate = first.begin_prompt({ClientId{9}});
    ASSERT_TRUE(duplicate);
    EXPECT_FALSE(*duplicate);
    EXPECT_EQ(first.snapshot().revision, before.revision);
    EXPECT_EQ(std::get<ClientPromptSnapshot>(first.snapshot().content).text, "a");
    auto moved = std::move(*opened);
    opened->reset();
    EXPECT_TRUE(first.has_prompt());

    auto other = second.begin_prompt({});
    ASSERT_TRUE(other);
    ASSERT_TRUE(*other);
    moved = std::move(*other);
    EXPECT_FALSE(first.has_prompt());
    EXPECT_GT(first.snapshot().revision, before.revision);
    EXPECT_TRUE(second.has_prompt());
    ASSERT_TRUE(second.show_message("retained"));
    const auto message = second.snapshot();
    moved.reset();
    EXPECT_FALSE(second.has_prompt());
    EXPECT_EQ(second.snapshot().revision, message.revision);
    EXPECT_EQ(std::get<ClientMessage>(second.snapshot().content).text, "retained");
    EXPECT_EQ(history.size(), 0U);
}

/** @brief Escape yields cancellation while explicit closure and owner destruction invalidate
 * pending leases. */
TEST(PromptEdit, DistinguishesCancellationFromOwnerClosure) {
    PromptHistory history;
    ClientStatus status;
    auto opened = status.begin_prompt({});
    ASSERT_TRUE(opened);
    ASSERT_TRUE(*opened);
    ASSERT_EQ(status.handle_prompt_key(key_table::escape_key, history).value(),
              PromptKeyResult::cancelled);
    auto cancelled = (*opened)->take().value();
    ASSERT_TRUE(cancelled);
    EXPECT_TRUE(std::holds_alternative<PromptCancellation>(*cancelled));
    EXPECT_FALSE(status.has_prompt());
    EXPECT_EQ(history.size(), 0U);

    opened = status.begin_prompt({});
    ASSERT_TRUE(opened);
    ASSERT_TRUE(*opened);
    EXPECT_TRUE(status.clear_prompt());
    const auto closed = (*opened)->take();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
    std::optional<PromptEdit> orphan;
    {
        ClientStatus owner;
        auto pending = owner.begin_prompt({});
        ASSERT_TRUE(pending);
        ASSERT_TRUE(*pending);
        orphan = std::move(*pending);
    }
    const auto destroyed = orphan->take();
    ASSERT_FALSE(destroyed);
    EXPECT_EQ(destroyed.error().code, TmuxErrorCode::closed);
}
} // namespace tmux_cxx
