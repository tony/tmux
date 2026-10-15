#include "pane/command_output.hpp"
#include "pane/pane.hpp"

#include <gtest/gtest.h>
#include <variant>

namespace tmux_cxx {
/** @brief Command output owns its styled cells while program bytes and freshness remain separate.
 */
TEST(PaneCommandOutput, SourceChangesPreserveProgramAndDisplayFreshness) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    for (unsigned index = 0; index < 32; ++index)
        ASSERT_TRUE(pane.terminal.ingest_program_output("p"));
    const auto program = pane.terminal.snapshot();
    const auto live = pane.screen_snapshot();
    ASSERT_TRUE(pane.append_command_output("\x1b[31m\xe4\xbd\xa0"
                                           "e\xcc\x81\n",
                                           WindowModeKeys::emacs));
    ASSERT_TRUE(pane.copy_mode);
    const auto &view = pane.copy_mode->view;
    ASSERT_TRUE(std::holds_alternative<CommandOutputSource>(view.state().source));
    const auto source = std::get<CommandOutputSource>(view.state().source);
    EXPECT_LT(source.revision, program.revision);
    EXPECT_TRUE(source.complete);
    EXPECT_FALSE(source.prefix_discarded);
    const auto printed = pane.screen_snapshot();
    EXPECT_GT(printed.revision, live.revision);
    EXPECT_EQ(printed.cells[0].text, U"\u4f60");
    EXPECT_EQ(printed.cells[0].width, 2);
    EXPECT_EQ(printed.cells[0].foreground,
              (terminal::TerminalColor{terminal::TerminalColorKind::indexed, 1}));
    EXPECT_EQ(printed.cells[1].width, 0);
    EXPECT_EQ(printed.cells[2].text, U"e\u0301");
    EXPECT_EQ(pane.terminal.snapshot().cells, program.cells);
    EXPECT_EQ(pane.terminal.revision(), program.revision);
    ASSERT_TRUE(pane.terminal.ingest_program_output("hidden"));
    EXPECT_EQ(pane.screen_snapshot().revision, printed.revision);
    EXPECT_EQ(pane.screen_snapshot().cells, printed.cells);
    EXPECT_TRUE(pane.cancel_copy_mode());
    EXPECT_FALSE(pane.copy_mode);
    EXPECT_GT(pane.screen_snapshot().revision, printed.revision);
    EXPECT_EQ(pane.screen_snapshot().cells, pane.terminal.snapshot().cells);
}

/** @brief Appending result lines preserves selection and viewport while empty output preserves
 * the chosen source. */
TEST(PaneCommandOutput, AppendPreservesRetainedNavigation) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    const auto empty = pane.append_command_output("", WindowModeKeys::emacs);
    ASSERT_TRUE(empty);
    EXPECT_FALSE(*empty);
    EXPECT_FALSE(pane.copy_mode);
    ASSERT_TRUE(pane.append_command_output("alpha\nbeta\n", WindowModeKeys::emacs));
    auto &view = pane.copy_mode->view;
    ASSERT_TRUE(view.begin_selection());
    ASSERT_TRUE(view.move(CopyCursorDirection::right, 2, WindowModeKeys::emacs));
    const auto before = view.state();
    ASSERT_TRUE(pane.append_command_output("gamma\n", WindowModeKeys::emacs));
    EXPECT_EQ(view.state().cursor, before.cursor);
    EXPECT_EQ(view.state().viewport_top, before.viewport_top);
    EXPECT_EQ(view.state().selection_anchor, before.selection_anchor);
    const auto selected = view.selected_text(WindowModeKeys::emacs, 32);
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, "al");
    const auto display = pane.screen_snapshot();
    ASSERT_TRUE(pane.append_command_output("", WindowModeKeys::emacs));
    EXPECT_EQ(pane.screen_snapshot().revision, display.revision);
    EXPECT_EQ(pane.screen_snapshot().cells, display.cells);
}

/** @brief Exact prefix eviction rebases surviving selection before clearing an evicted anchor.
 */
TEST(PaneCommandOutput, EvictionRebasesRetainedCoordinates) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    std::string lines;
    for (unsigned index = 0; index < 1002; ++index)
        lines += "r" + std::to_string(index) + "\n";
    ASSERT_TRUE(pane.append_command_output(lines, WindowModeKeys::emacs));
    auto &view = pane.copy_mode->view;
    ASSERT_TRUE(view.move(CopyCursorDirection::down, 1, WindowModeKeys::emacs));
    ASSERT_TRUE(view.begin_selection());
    ASSERT_TRUE(view.move(CopyCursorDirection::right, 2, WindowModeKeys::emacs));
    ASSERT_TRUE(pane.append_command_output("last\n", WindowModeKeys::emacs));
    ASSERT_TRUE(view.state().selection_anchor);
    EXPECT_EQ(view.state().selection_anchor->row, 0U);
    EXPECT_EQ(view.state().cursor.row, 0U);
    const auto selected = view.selected_text(WindowModeKeys::emacs, 32);
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, "r1");
    ASSERT_TRUE(pane.append_command_output("later\n", WindowModeKeys::emacs));
    EXPECT_FALSE(view.state().selection_anchor);
    EXPECT_EQ(view.state().cursor.row, 0U);
    EXPECT_TRUE(std::get<CommandOutputSource>(view.state().source).prefix_discarded);
}

/** @brief Appending after view reflow preserves a selected logical cell independently of parser
 * geometry. */
TEST(PaneCommandOutput, AppendAfterResizePreservesWideCellSelection) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    ASSERT_TRUE(pane.append_command_output("ab\xe7\x95\x8c"
                                           "cdEF\nnext\n",
                                           WindowModeKeys::emacs));
    auto &view = pane.copy_mode->view;
    auto narrow = view.resized({3, 3}, WindowModeKeys::emacs);
    ASSERT_TRUE(narrow);
    view = std::move(*narrow);
    ASSERT_TRUE(view.move_to(CopyCursorDestination::history_start, WindowModeKeys::emacs));
    ASSERT_TRUE(view.move(CopyCursorDirection::right, 3, WindowModeKeys::emacs));
    ASSERT_TRUE(view.begin_selection());
    ASSERT_TRUE(view.move(CopyCursorDirection::right, 2, WindowModeKeys::emacs));
    const auto before = view.state();
    const auto selected = view.selected_text(WindowModeKeys::emacs, 32);
    ASSERT_TRUE(selected);
    ASSERT_FALSE(selected->empty());
    ASSERT_TRUE(pane.append_command_output("tail\n", WindowModeKeys::emacs));
    EXPECT_EQ(view.state().size, (terminal::CellSize{3, 3}));
    EXPECT_EQ(view.state().cursor, before.cursor);
    EXPECT_EQ(view.state().viewport_top, before.viewport_top);
    EXPECT_EQ(view.state().selection_anchor, before.selection_anchor);
    const auto appended_selection = view.selected_text(WindowModeKeys::emacs, 32);
    ASSERT_TRUE(appended_selection);
    EXPECT_EQ(*appended_selection, *selected);
    EXPECT_EQ(pane.terminal.snapshot().size, (terminal::CellSize{2, 8}));
}

/** @brief Command terminal queries, resets, and failed admission never enter program streams. */
TEST(PaneCommandOutput, ResetAndRepliesStayWithinCommandBacking) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    ASSERT_TRUE(pane.terminal.ingest_program_output("shell"));
    const auto program = pane.terminal.snapshot();
    const auto capacity = pane.program_input.remaining_capacity();
    ASSERT_TRUE(pane.append_command_output("first\nsecond\nthird\n", WindowModeKeys::emacs));
    auto &view = pane.copy_mode->view;
    ASSERT_TRUE(view.begin_selection());
    ASSERT_TRUE(pane.append_command_output("\x1b[6n\x1b[3Jlast\n", WindowModeKeys::emacs));
    EXPECT_FALSE(view.state().selection_anchor);
    EXPECT_EQ(pane.program_input.remaining_capacity(), capacity);
    EXPECT_EQ(pane.output.tail_offset(), 0U);
    EXPECT_TRUE(pane.terminal.take_program_replies().empty());
    EXPECT_EQ(pane.terminal.snapshot().cells, program.cells);
    EXPECT_EQ(pane.terminal.snapshot().revision, program.revision);
    const auto before = view.state();
    const auto rejected =
        pane.append_command_output(std::string(65537, 'x'), WindowModeKeys::emacs);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(view.state(), before);
}

/** @brief A first append that fails after parsing exposes incomplete command backing and the
 * original failure. */
TEST(PaneCommandOutput, FirstParserFailureRetainsIncompleteSource) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    ASSERT_TRUE(pane.terminal.ingest_program_output("shell"));
    std::string queries;
    for (unsigned index = 0; index < 15000; ++index)
        queries += "\x1b[6n";
    const auto appended = pane.append_command_output(queries, WindowModeKeys::emacs);
    ASSERT_FALSE(appended);
    EXPECT_EQ(appended.error().code, TmuxErrorCode::protocol);
    ASSERT_TRUE(pane.copy_mode);
    EXPECT_FALSE(std::get<CommandOutputSource>(pane.copy_mode->view.state().source).complete);
    EXPECT_FALSE(pane.screen_snapshot().complete);
    EXPECT_TRUE(pane.terminal.snapshot().complete);
    EXPECT_TRUE(pane.terminal.take_program_replies().empty());
    EXPECT_EQ(pane.output.tail_offset(), 0U);
    EXPECT_FALSE(pane.program_input.delivery_pending());
}

/** @brief Frozen pane views keep freshness stable while parsing advances and refresh on
 * cancellation. */
TEST(PaneCopyMode, DisplayFreshnessSurvivesProgramAndModeCounterCollisions) {
    Pane pane{PaneId{1}, WindowId{1}, {2, 8}};
    ASSERT_TRUE(pane.terminal.ingest_program_output("abc"));
    const auto program = pane.screen_snapshot();
    auto mode = CopyMode::capture(pane.terminal.history_snapshot(), WindowModeKeys::emacs);
    ASSERT_TRUE(mode);
    pane.copy_mode = PaneCopyMode{std::move(*mode), nullptr};
    pane.touch_copy_display();
    const auto frozen = pane.screen_snapshot();
    EXPECT_GT(frozen.revision, program.revision);
    ASSERT_TRUE(pane.terminal.ingest_program_output("DEF"));
    const auto still_frozen = pane.screen_snapshot();
    EXPECT_EQ(still_frozen.cells, frozen.cells);
    EXPECT_EQ(still_frozen.revision, frozen.revision);
    ASSERT_TRUE(pane.copy_mode->view.begin_selection());
    pane.touch_copy_display();
    const auto selected = pane.screen_snapshot();
    EXPECT_GT(selected.revision, frozen.revision);
    ASSERT_TRUE(pane.cancel_copy_mode());
    const auto restored = pane.screen_snapshot();
    EXPECT_GT(restored.revision, selected.revision);
    EXPECT_NE(restored.cells, frozen.cells);
    EXPECT_EQ(restored.revision, pane.display_revision());
}
} // namespace tmux_cxx
