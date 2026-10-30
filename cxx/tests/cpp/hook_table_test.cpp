#include "commands/command_queue.hpp"
#include "hook/hook_table.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace tmux_cxx {
namespace {
/** @brief Borrow the real command catalog without starting a server during test discovery. */
const commands::CommandCatalog &hook_commands() {
    static const auto catalogs = build_server_api_catalogs();
    if (!catalogs)
        throw std::runtime_error(catalogs.error().message);
    return catalogs->stock_commands;
}

/** @brief Execute sparse stored members in numeric order through fresh typed command requests. */
TEST(HookTable, SparseMembersKeepNumericOrder) {
    HookTable table;
    const auto five =
        commands::CommandList::from_control_text(hook_commands(), "set-buffer -b trace five");
    const auto two =
        commands::CommandList::from_control_text(hook_commands(), "set-buffer -b trace two");
    const auto zero =
        commands::CommandList::from_control_text(hook_commands(), "set-buffer -b trace zero");
    const auto replacement = commands::CommandList::from_control_text(
        hook_commands(), "set-buffer -b trace replacement");
    ASSERT_TRUE(five);
    ASSERT_TRUE(two);
    ASSERT_TRUE(zero);
    ASSERT_TRUE(replacement);
    ASSERT_TRUE(table.set_member("session-renamed", 5, *five));
    ASSERT_TRUE(table.set_member("session-renamed", 2, *two));
    const auto appended = table.append("session-renamed", *zero);
    ASSERT_TRUE(appended);
    EXPECT_EQ(*appended, 0U);
    ASSERT_TRUE(table.set_member("session-renamed", 2, *replacement));
    const auto *members = table.local("session-renamed");
    ASSERT_NE(members, nullptr);
    Server server;
    commands::CommandQueue queue;
    std::vector<std::uint32_t> indices;
    std::vector<std::string> values;
    for (const auto &[index, body] : *members) {
        indices.push_back(index);
        ASSERT_TRUE(queue.enqueue(body, {}, commands::CommandSource::submitted));
        const auto event = queue.advance_one(server, &hook_commands());
        ASSERT_TRUE(event);
        ASSERT_TRUE(event->outcome);
        const auto value = server.read_paste_buffer("trace");
        ASSERT_TRUE(value);
        values.push_back(*value);
    }
    EXPECT_EQ(indices, (std::vector<std::uint32_t>{0, 2, 5}));
    EXPECT_EQ(values, (std::vector<std::string>{"zero", "replacement", "five"}));
}

/** @brief Preserve inheritance boundaries and occupied empty members until their explicit removal.
 */
TEST(HookTable, AbsentEmptyArrayAndEmptyMemberStayDistinct) {
    HookTable table;
    const auto empty = commands::CommandList::from_control_text(hook_commands(), "# empty member");
    ASSERT_TRUE(empty);
    EXPECT_EQ(table.local("session-renamed"), nullptr);
    ASSERT_TRUE(table.replace("session-renamed", std::nullopt));
    ASSERT_NE(table.local("session-renamed"), nullptr);
    EXPECT_TRUE(table.local("session-renamed")->empty());
    ASSERT_TRUE(table.set_member("session-renamed", 0, *empty));
    const auto appended = table.append("session-renamed", *empty);
    ASSERT_TRUE(appended);
    EXPECT_EQ(*appended, 1U);
    EXPECT_EQ(table.local("session-renamed")->at(0).size(), 0U);
    EXPECT_TRUE(table.remove_member("session-renamed", 0));
    EXPECT_TRUE(table.remove_member("session-renamed", 1));
    ASSERT_NE(table.local("session-renamed"), nullptr);
    EXPECT_TRUE(table.local("session-renamed")->empty());
    EXPECT_FALSE(table.remove_member("session-renamed", 1));
    EXPECT_TRUE(table.unset("session-renamed"));
    EXPECT_EQ(table.local("session-renamed"), nullptr);
    EXPECT_FALSE(table.unset("session-renamed"));
}

/** @brief Retain reusable definitions and admitted requests after their assignment disappears. */
TEST(HookTable, RetainedDefinitionsSurviveReplacementAndRemoval) {
    const auto original =
        commands::CommandList::from_control_text(hook_commands(), "set-buffer -b trace original");
    const auto replacement = commands::CommandList::from_control_text(
        hook_commands(), "set-buffer -b trace replacement");
    ASSERT_TRUE(original);
    ASSERT_TRUE(replacement);
    HookTable table;
    ASSERT_TRUE(table.replace("session-renamed", *original));
    const auto retained = *table.local("session-renamed");
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(retained.at(0), {}, commands::CommandSource::submitted));
    ASSERT_TRUE(table.replace("session-renamed", *replacement));
    ASSERT_TRUE(table.unset("session-renamed"));
    ASSERT_TRUE(queue.enqueue(retained.at(0), {}, commands::CommandSource::submitted));
    for (unsigned invocation = 0; invocation != 2; ++invocation) {
        const auto event = queue.advance_one(server, &hook_commands());
        ASSERT_TRUE(event);
        ASSERT_TRUE(event->outcome);
        const auto value = server.read_paste_buffer("trace");
        ASSERT_TRUE(value);
        EXPECT_EQ(*value, "original");
        ASSERT_TRUE(server.delete_paste_buffer("trace"));
    }
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(retained.at(0).group_id(), original->group_id());
}

/** @brief Bound empty overrides and names while preserving every previously accepted assignment. */
TEST(HookTable, EmptyOverridesAndNamesConsumeBoundedStorage) {
    HookTable table;
    for (std::size_t index = 0; index != hook_table_name_limit; ++index)
        ASSERT_TRUE(table.replace("hook-" + std::to_string(index), std::nullopt));
    const auto full = table.replace("overflow", std::nullopt);
    ASSERT_FALSE(full);
    EXPECT_EQ(full.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(table.local("overflow"), nullptr);
    ASSERT_TRUE(table.replace("hook-0", std::nullopt));
    EXPECT_FALSE(table.replace("", std::nullopt));
    EXPECT_FALSE(table.replace(std::string(hook_name_byte_limit + 1, 'h'), std::nullopt));
    EXPECT_FALSE(table.replace(std::string{"bad\0hook", 8}, std::nullopt));
    ASSERT_TRUE(table.unset("hook-0"));
    EXPECT_TRUE(table.replace("overflow", std::nullopt));
}

/** @brief Charge empty indexed bodies and release capacity only when their members are removed. */
TEST(HookTable, EmptyMembersConsumeBoundedStorage) {
    HookTable table;
    const auto empty = commands::CommandList::from_control_text(hook_commands(), "# empty member");
    ASSERT_TRUE(empty);
    for (std::uint32_t index = 0; index != hook_table_member_limit; ++index)
        ASSERT_TRUE(table.set_member("session-renamed", index, *empty));
    const auto full = table.append("session-renamed", *empty);
    ASSERT_FALSE(full);
    EXPECT_EQ(full.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(table.local("session-renamed")->size(), hook_table_member_limit);
    ASSERT_TRUE(table.set_member("session-renamed", 2, *empty));
    ASSERT_TRUE(table.remove_member("session-renamed", 2));
    const auto reused = table.append("session-renamed", *empty);
    ASSERT_TRUE(reused);
    EXPECT_EQ(*reused, 2U);
}

/** @brief Reject oversized retained definitions before altering stored members or their byte
 * charge. */
TEST(HookTable, RetainedArgumentBytesAreBoundedAcrossHooks) {
    HookTable table;
    const auto original =
        commands::CommandList::from_control_text(hook_commands(), "set-buffer -b trace original");
    // Typed requests, inspectable arguments, and hook facts let two bodies fit, but not three.
    const auto body = commands::CommandList::from_control_text(
        hook_commands(), "set-buffer -b trace " + std::string(40U * 1024U, 'x'));
    ASSERT_TRUE(original);
    ASSERT_TRUE(body);
    ASSERT_TRUE(table.replace("small", *original));
    for (unsigned index = 0; index != 2; ++index)
        ASSERT_TRUE(table.replace("hook-" + std::to_string(index), *body));
    const auto replacement = table.replace("small", *body);
    ASSERT_FALSE(replacement);
    EXPECT_EQ(replacement.error().code, TmuxErrorCode::backpressure);
    ASSERT_NE(table.local("small"), nullptr);
    EXPECT_EQ(table.local("small")->at(0).group_id(), original->group_id());
    EXPECT_EQ(table.local("hook-0")->at(0).group_id(), body->group_id());
    const auto full = table.replace("overflow", *body);
    ASSERT_FALSE(full);
    EXPECT_EQ(full.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(table.local("overflow"), nullptr);
    ASSERT_TRUE(table.replace("hook-0", *body));
    ASSERT_TRUE(table.unset("hook-1"));
    EXPECT_TRUE(table.replace("overflow", *body));
    EXPECT_EQ(table.local("hook-0")->at(0).group_id(), body->group_id());
}

/** @brief Bound prepared command counts independently of member and argument-byte storage. */
TEST(HookTable, CommandCountsAreBoundedAcrossMembers) {
    HookTable table;
    std::string text;
    for (unsigned index = 0; index != 128; ++index)
        text += "set-buffer -b trace x;";
    const auto body = commands::CommandList::from_control_text(hook_commands(), text);
    ASSERT_TRUE(body);
    ASSERT_EQ(body->size(), 128U);
    for (unsigned index = 0; index != hook_table_command_limit / 128; ++index)
        ASSERT_TRUE(table.set_member("session-renamed", index, *body));
    const auto full = table.append("session-renamed", *body);
    ASSERT_FALSE(full);
    EXPECT_EQ(full.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(table.local("session-renamed")->size(), hook_table_command_limit / 128);
    ASSERT_TRUE(table.replace("session-renamed", std::nullopt));
    EXPECT_TRUE(table.append("session-renamed", *body));
}
} // namespace
} // namespace tmux_cxx
