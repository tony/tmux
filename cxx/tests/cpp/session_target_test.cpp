#include "commands/session_target.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Numeric session targets cannot fall back to similarly named sessions after deletion. */
TEST(SessionTarget, NumericIdentitiesNeverResolveNames) {
    Server server;
    const auto named = server.create_session("$2", "/bin/cat");
    const auto identified = server.create_session("identified", "/bin/cat");
    ASSERT_TRUE(named);
    ASSERT_TRUE(identified);
    ASSERT_EQ(identified->id.value, 2U);
    const auto target = commands::resolve_session_target(server, "$2");
    ASSERT_TRUE(target);
    ASSERT_EQ(*target, identified->id);
    ASSERT_TRUE(server.kill_session(*target));
    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().id, named->id);
    const auto absent = commands::resolve_session_target(server, "$2");
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().code, TmuxErrorCode::not_found);
    const auto padded = commands::resolve_session_target(server, "$01");
    ASSERT_TRUE(padded);
    EXPECT_EQ(*padded, named->id);
}
} // namespace tmux_cxx
