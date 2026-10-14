#include "protocol/tmux/control/command_line.hpp"

#include <gtest/gtest.h>

namespace tmux_cxx::protocol::tmux::control {
/** @brief The single-command adapter preserves arguments and rejects multi-command input. */
TEST(ControlCommandLine, SingleCommandAdapterRejectsGroups) {
    auto parsed = parse_command_line(R"(rename-session -t 'old name' "new name" escaped\ value)");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(*parsed, (std::vector<std::string>{"rename-session", "-t", "old name", "new name",
                                                 "escaped value"}));

    EXPECT_FALSE(parse_command_line("list-sessions ; new-session -d"));
    EXPECT_FALSE(parse_command_line("rename-session 'unfinished"));
    EXPECT_FALSE(parse_command_line("list-sessions\r"));
}

/** @brief Group parsing retains quoted separators, empty arguments, and escaped trailing
 * semicolons. */
TEST(ControlCommandLine, GroupsPreserveArgumentBoundariesBeforeEffects) {
    const auto parsed = parse_command_list(
        R"(set-buffer -b literal ';'; rename-session -t old ""; set-buffer escaped\;;)");
    ASSERT_TRUE(parsed);
    EXPECT_EQ(*parsed, (std::vector<std::vector<std::string>>{{"set-buffer", "-b", "literal", ";"},
                                                              {"rename-session", "-t", "old", ""},
                                                              {"set-buffer", "escaped;"}}));
    EXPECT_FALSE(parse_command_list("set-buffer one; rename-session 'unfinished"));
    EXPECT_FALSE(parse_command_list("set-buffer one; rename-session trailing\\"));
    EXPECT_FALSE(parse_command_list("set-buffer one; rename-session bad\r"));
    EXPECT_FALSE(parse_command_list(std::string(65537, 'x')));
}
} // namespace tmux_cxx::protocol::tmux::control
