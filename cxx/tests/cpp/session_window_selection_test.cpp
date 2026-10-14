#include <tmux_cxx/session/operations/read_session_window_selection.hpp>

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Previous selections retain session membership, survive no-ops, and determine closure
 * fallback. */
TEST(SessionWindowSelection, PreviousMembershipsStaySessionOwned) {
    Server server;
    const auto source = server.create_session("selection-source", "/bin/cat");
    const auto other = server.create_session("selection-other", "/bin/cat");
    ASSERT_TRUE(source);
    ASSERT_TRUE(other);
    const auto linked = server.link_window(source->window, other->id, 7);
    const auto second = server.create_window(source->id, 2, "second", "/bin/cat");
    const auto third = server.create_window(source->id, 5, "third", "/bin/cat");
    ASSERT_TRUE(linked);
    ASSERT_TRUE(second);
    ASSERT_TRUE(third);
    ASSERT_TRUE(server.select_window(second->id));
    ASSERT_TRUE(server.select_window(third->id));
    const auto selected = server.session_window_selection(source->id);
    ASSERT_TRUE(selected);
    EXPECT_EQ(selected->current_link, third->id);
    EXPECT_EQ(selected->previous_link, second->id);
    ASSERT_TRUE(server.select_window(third->id));
    const auto unchanged = server.session_window_selection(source->id);
    ASSERT_TRUE(unchanged);
    EXPECT_EQ(unchanged->revision, selected->revision);
    EXPECT_EQ(unchanged->previous_link, second->id);
    ASSERT_TRUE(server.unlink_window(third->id));
    const auto restored = server.session_window_selection(source->id);
    ASSERT_TRUE(restored);
    EXPECT_EQ(restored->current_link, second->id);
    EXPECT_EQ(restored->previous_link, source->link);
    const auto sibling = server.session_window_selection(other->id);
    ASSERT_TRUE(sibling);
    EXPECT_EQ(sibling->current_link, other->link);
    EXPECT_FALSE(sibling->previous_link);
    ASSERT_TRUE(server.unlink_window(source->link));
    EXPECT_FALSE(server.session_window_selection(source->id)->previous_link);
    ASSERT_TRUE(server.kill_session(source->id));
    const auto stale = server.session_window_selection(source->id);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.window(linked->window)->id, source->window);
}
} // namespace tmux_cxx
