#include "terminal/scalar_width.hpp"
#include "terminal/terminal_state.hpp"

#include <gtest/gtest.h>

namespace tmux_cxx::terminal {
namespace {
/** @brief Collect copied cell text without adding wide-cell continuation glyphs. */
std::u32string history_line_text(const TerminalLine &line) {
    std::u32string text;
    for (const auto &cell : line.cells) {
        text += cell.text;
    }
    return text;
}
} // namespace

/** @brief Literal rendering uses parser widths while rejecting values outside Unicode scalars. */
TEST(TerminalState, ScalarWidthsPreserveControlsAndCombining) {
    for (const auto &[scalar, width] : {std::pair{U'A', 1},
                                        {U'你', 2},
                                        {U'\u0301', 0},
                                        {U'\0', 0},
                                        {U'\x1b', -1},
                                        {U'\x7f', -1},
                                        {U'\x85', -1}}) {
        const auto measured = scalar_width(scalar);
        ASSERT_TRUE(measured);
        EXPECT_EQ(*measured, width);
    }
    for (const auto invalid : {char32_t{0xd800}, char32_t{0xdfff}, char32_t{0x110000}}) {
        const auto measured = scalar_width(invalid);
        ASSERT_FALSE(measured);
        EXPECT_EQ(measured.error().code, TmuxErrorCode::invalid_argument);
    }
    TerminalState parsed({1, 8});
    ASSERT_TRUE(parsed.ingest_program_output("A你e\u0301"));
    const auto screen = parsed.snapshot();
    EXPECT_EQ(screen.cells[0].width, 1U);
    EXPECT_EQ(screen.cells[1].width, 2U);
    EXPECT_EQ(screen.cells[3].text, U"e\u0301");
}

/** @brief A one-row pane retains wrapped and newline-scrolled rows with exact bounded loss. */
TEST(TerminalHistory, OneRowScrollingPreservesBoundariesAndLoss) {
    TerminalState terminal({1, 4}, 2);
    ASSERT_TRUE(terminal.ingest_program_output("abcdEF"));
    auto captured = terminal.history_snapshot();
    ASSERT_EQ(captured.history_lines, 1U);
    ASSERT_EQ(captured.lines.size(), 2U);
    EXPECT_EQ(history_line_text(captured.lines[0]), U"abcd");
    EXPECT_EQ(history_line_text(captured.lines[1]), U"EF  ");
    EXPECT_FALSE(captured.lines[0].continuation);
    EXPECT_TRUE(captured.lines[1].continuation);
    ASSERT_TRUE(terminal.ingest_program_output("\r\nGH\r\nIJ"));
    captured = terminal.history_snapshot();
    ASSERT_EQ(captured.history_lines, 2U);
    ASSERT_EQ(captured.lines.size(), 3U);
    EXPECT_EQ(history_line_text(captured.lines[0]), U"EF  ");
    EXPECT_EQ(history_line_text(captured.lines[1]), U"GH  ");
    EXPECT_EQ(history_line_text(captured.lines[2]), U"IJ  ");
    EXPECT_TRUE(captured.lines[0].continuation);
    EXPECT_FALSE(captured.lines[1].continuation);
    EXPECT_FALSE(captured.lines[2].continuation);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 1U);
    EXPECT_EQ(terminal.history_usage().clear_count, 0U);
    EXPECT_TRUE(captured.history_gap);
    EXPECT_TRUE(captured.complete);

    TerminalState unretained({1, 4}, 0);
    ASSERT_TRUE(unretained.ingest_program_output("abcdEF\r\nGH"));
    EXPECT_EQ(unretained.history_usage().lines, 0U);
    EXPECT_EQ(unretained.history_usage().discarded_lines, 2U);
    EXPECT_TRUE(unretained.history_snapshot().history_gap);
}

/** @brief Full-region scrolling retains outgoing primary rows while erase and alternate screens
 * do not. */
TEST(TerminalHistory, FullHeightScrollDiffersFromEraseAndAlternate) {
    for (const auto rows : {1U, 2U}) {
        SCOPED_TRACE(rows);
        TerminalState terminal({static_cast<std::uint16_t>(rows), 4}, 4);
        ASSERT_TRUE(terminal.ingest_program_output(rows == 1 ? "abc" : "abc\r\ndef"));
        ASSERT_TRUE(terminal.ingest_program_output("\x1b[2J"));
        EXPECT_EQ(terminal.history_usage().lines, 0U);
        EXPECT_EQ(terminal.history_usage().discarded_lines, 0U);
        ASSERT_TRUE(terminal.ingest_program_output(rows == 1 ? "\rabc" : "\x1b[Habc\r\ndef"));
        ASSERT_TRUE(terminal.ingest_program_output("\x1b[2S"));
        auto captured = terminal.history_snapshot();
        ASSERT_EQ(captured.history_lines, rows);
        EXPECT_EQ(history_line_text(captured.lines[0]), U"abc ");
        if (rows == 2)
            EXPECT_EQ(history_line_text(captured.lines[1]), U"def ");
        EXPECT_EQ(terminal.history_usage().discarded_lines, 0U);
        ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049hALT\r\nNEXT\x1b[2S"));
        captured = terminal.history_snapshot();
        EXPECT_TRUE(captured.alternate_screen);
        EXPECT_EQ(captured.history_lines, 0U);
        EXPECT_EQ(terminal.history_usage().lines, rows);
        EXPECT_EQ(terminal.history_usage().discarded_lines, 0U);
        ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049l"));
        captured = terminal.history_snapshot();
        ASSERT_EQ(captured.history_lines, rows);
        EXPECT_EQ(history_line_text(captured.lines[0]), U"abc ");
    }
}

/** @brief Retain written spaces and wide-cell extents separately from unoccupied row padding. */
TEST(TerminalHistory, OccupiedColumnsSurviveCaptureAndHistoryResize) {
    TerminalState terminal({2, 8}, 4);
    ASSERT_TRUE(terminal.ingest_program_output("ab  \r\n\u754c "));
    const auto first = terminal.history_snapshot();
    ASSERT_EQ(first.lines.size(), 2U);
    EXPECT_EQ(first.lines[0].used_columns, 4U);
    EXPECT_EQ(first.lines[1].used_columns, 3U);
    EXPECT_EQ(first.lines[1].cells[0].width, 2U);
    EXPECT_EQ(first.lines[1].cells[1].width, 0U);
    ASSERT_TRUE(terminal.ingest_program_output("\r\nZ"));
    ASSERT_TRUE(terminal.resize({2, 4}));
    const auto retained = terminal.history_snapshot();
    ASSERT_EQ(retained.history_lines, 1U);
    EXPECT_EQ(retained.lines[0].cells.size(), 8U);
    EXPECT_EQ(retained.lines[0].used_columns, 4U);
    EXPECT_EQ(retained.lines.back().used_columns, 1U);

    TerminalState blank({2, 8});
    const auto empty = blank.history_snapshot();
    EXPECT_EQ(empty.lines[0].used_columns, 0U);
    EXPECT_EQ(empty.lines[1].used_columns, 0U);
}

/** @brief Preserve chronological soft and hard row boundaries across every delivery fragment. */
TEST(TerminalHistory, ChunkedRowsRetainBoundaryMetadata) {
    constexpr std::string_view output = "abcdEF\r\nGH\r\nIJ";
    for (std::size_t chunk_size = 1; chunk_size <= output.size(); ++chunk_size) {
        TerminalState terminal({2, 4}, 4);
        for (std::size_t offset = 0; offset < output.size(); offset += chunk_size) {
            ASSERT_TRUE(terminal.ingest_program_output(output.substr(offset, chunk_size)));
        }
        const auto history = terminal.history_snapshot();
        ASSERT_EQ(history.lines.size(), 4);
        EXPECT_EQ(history.history_lines, 2);
        EXPECT_FALSE(history.history_gap);
        EXPECT_TRUE(history.complete);
        EXPECT_EQ(history.cursor, (CellPosition{1, 2}));
        EXPECT_EQ(history_line_text(history.lines[0]), U"abcd");
        EXPECT_EQ(history_line_text(history.lines[1]), U"EF  ");
        EXPECT_EQ(history_line_text(history.lines[2]), U"GH  ");
        EXPECT_EQ(history_line_text(history.lines[3]), U"IJ  ");
        EXPECT_FALSE(history.lines[0].continuation);
        EXPECT_TRUE(history.lines[1].continuation);
        EXPECT_FALSE(history.lines[2].continuation);
        EXPECT_FALSE(history.lines[3].continuation);
    }
}

/** @brief Capture disappearing metadata before a multirow scroll replaces visible line information.
 */
TEST(TerminalHistory, MultipleRowScrollUsesOutgoingBoundaries) {
    TerminalState terminal({4, 4}, 6);
    ASSERT_TRUE(terminal.ingest_program_output("abcdEF\r\nGH\r\nIJ\x1b[2S"));
    const auto history = terminal.history_snapshot();
    ASSERT_EQ(history.lines.size(), 6);
    EXPECT_EQ(history.history_lines, 2);
    EXPECT_EQ(history_line_text(history.lines[0]), U"abcd");
    EXPECT_EQ(history_line_text(history.lines[1]), U"EF  ");
    EXPECT_EQ(history_line_text(history.lines[2]), U"GH  ");
    EXPECT_FALSE(history.lines[0].continuation);
    EXPECT_TRUE(history.lines[1].continuation);
    for (std::size_t row = 2; row < history.lines.size(); ++row) {
        EXPECT_FALSE(history.lines[row].continuation);
    }
}

/** @brief Preserve original retained widths and restored continuation when resizing pushes and pops
 * rows. */
TEST(TerminalHistory, ResizeRetainsWidthsAndRestoresBoundaries) {
    TerminalState terminal({4, 4}, 6);
    ASSERT_TRUE(terminal.ingest_program_output("abcdEF\r\nGH\r\nIJ"));
    ASSERT_TRUE(terminal.resize({2, 6}));
    const auto pushed = terminal.history_snapshot();
    ASSERT_EQ(pushed.lines.size(), 4);
    EXPECT_EQ(pushed.history_lines, 2);
    EXPECT_EQ(pushed.lines[0].cells.size(), 4);
    EXPECT_EQ(pushed.lines[1].cells.size(), 4);
    EXPECT_EQ(pushed.lines[2].cells.size(), 6);
    EXPECT_TRUE(pushed.lines[1].continuation);
    ASSERT_TRUE(terminal.resize({4, 3}));
    auto restored = terminal.history_snapshot();
    ASSERT_EQ(restored.lines.size(), 4);
    EXPECT_EQ(restored.history_lines, 0);
    EXPECT_EQ(history_line_text(restored.lines[0]), U"abc");
    EXPECT_EQ(history_line_text(restored.lines[1]), U"EF ");
    EXPECT_TRUE(restored.lines[1].continuation);
    EXPECT_FALSE(restored.lines[2].continuation);
    ASSERT_TRUE(terminal.resize({4, 7}));
    restored = terminal.history_snapshot();
    EXPECT_TRUE(restored.lines[1].continuation);
    EXPECT_EQ(history_line_text(pushed.lines[0]), U"abcd");
}

/** @brief Count exact lost rows at capacity and on clear without treating resize restoration as
 * loss. */
TEST(TerminalHistory, LossCountersTrackDisplacementAndClear) {
    TerminalState terminal({2, 4}, 2); ///< Retain two primary history rows across each transition.
    EXPECT_EQ(terminal.history_usage().discarded_lines, 0U);
    EXPECT_EQ(terminal.history_usage().clear_count, 0U);
    ASSERT_TRUE(terminal.ingest_program_output("A\r\nB\r\nC\r\nD"));
    EXPECT_EQ(terminal.history_usage().lines, 2U);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 0U);

    ASSERT_TRUE(terminal.ingest_program_output("\r\nE\r\nF"));
    EXPECT_EQ(terminal.history_usage().lines, 2U);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 2U);
    EXPECT_EQ(terminal.history_usage().clear_count, 0U);

    ASSERT_TRUE(terminal.ingest_program_output("\x1b[3J"));
    EXPECT_EQ(terminal.history_usage().lines, 0U);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 4U);
    EXPECT_EQ(terminal.history_usage().clear_count, 1U);
    EXPECT_TRUE(terminal.history_snapshot().history_gap);
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[3J"));
    EXPECT_EQ(terminal.history_usage().discarded_lines, 4U);
    EXPECT_EQ(terminal.history_usage().clear_count, 2U);

    ASSERT_TRUE(terminal.ingest_program_output("\r\nG\r\nH"));
    ASSERT_EQ(terminal.history_usage().lines, 2U);
    ASSERT_TRUE(terminal.resize({4, 4}));
    EXPECT_EQ(terminal.history_usage().lines, 0U);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 4U);
    EXPECT_EQ(terminal.history_usage().clear_count, 2U);
}

/** @brief Count every outgoing primary row when history retention is disabled. */
TEST(TerminalHistory, ZeroHistoryCountsEveryDiscardedRow) {
    TerminalState terminal({2, 4}, 0); ///< Exercise direct drops without a retained history prefix.
    ASSERT_TRUE(terminal.ingest_program_output("A\r\nB\r\nC\r\nD"));
    EXPECT_EQ(terminal.history_usage().lines, 0U);
    EXPECT_EQ(terminal.history_usage().discarded_lines, 2U);
    EXPECT_EQ(terminal.history_usage().clear_count, 0U);
    EXPECT_TRUE(terminal.history_snapshot().history_gap);
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[3J"));
    EXPECT_EQ(terminal.history_usage().discarded_lines, 2U);
    EXPECT_EQ(terminal.history_usage().clear_count, 1U);
}

/** @brief Keep discarded primary-history evidence separate from active alternate-screen captures.
 */
TEST(TerminalHistory, EvictionAndAlternateScreenRemainSeparate) {
    TerminalState terminal({2, 4}, 1);
    ASSERT_TRUE(terminal.ingest_program_output("abcdEF\r\nGH\r\nIJ"));
    auto primary = terminal.history_snapshot();
    ASSERT_EQ(primary.lines.size(), 3);
    EXPECT_EQ(primary.history_lines, 1);
    EXPECT_TRUE(primary.history_gap);
    EXPECT_TRUE(primary.lines[0].continuation);
    EXPECT_EQ(history_line_text(primary.lines[0]), U"EF  ");
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049h\x1b[H\x1b[2JmnopQR\r\nST\r\nUV"));
    const auto alternate = terminal.history_snapshot();
    ASSERT_EQ(alternate.lines.size(), 2);
    EXPECT_TRUE(alternate.alternate_screen);
    EXPECT_EQ(alternate.history_lines, 0);
    EXPECT_FALSE(alternate.history_gap);
    EXPECT_EQ(history_line_text(alternate.lines[0]), U"ST  ");
    EXPECT_EQ(history_line_text(alternate.lines[1]), U"UV  ");
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049l"));
    primary = terminal.history_snapshot();
    EXPECT_EQ(primary.history_lines, 1);
    EXPECT_TRUE(primary.history_gap);
    EXPECT_TRUE(primary.lines[0].continuation);
    EXPECT_EQ(history_line_text(primary.lines[0]), U"EF  ");
    TerminalState discarded({2, 4}, 0);
    ASSERT_TRUE(discarded.ingest_program_output("abcdEF\r\nGH\r\nIJ"));
    EXPECT_TRUE(discarded.history_snapshot().complete);
    EXPECT_EQ(discarded.history_snapshot().history_lines, 0);
    EXPECT_TRUE(discarded.history_snapshot().history_gap);
}

/** @brief Copy independently owned rows without draining replies or disturbing partial parser
 * state. */
TEST(TerminalHistory, CaptureIsIndependentAndPreservesParserContinuation) {
    TerminalState terminal({2, 4}, 4);
    ASSERT_TRUE(terminal.ingest_program_output("abcdEF\r\nGH\r\nIJ\x1b[6n\x1b[31"));
    const auto before = terminal.snapshot();
    auto captured = terminal.history_snapshot();
    EXPECT_EQ(captured.revision, before.revision);
    EXPECT_EQ(terminal.snapshot().revision, before.revision);
    EXPECT_EQ(terminal.snapshot().cells, before.cells);
    EXPECT_EQ(terminal.snapshot().cursor, before.cursor);
    EXPECT_EQ(terminal.take_program_replies(), "\x1b[2;3R");
    captured.lines[0].cells[0].text = U"changed";
    EXPECT_EQ(history_line_text(terminal.history_snapshot().lines[0]), U"abcd");
    ASSERT_TRUE(terminal.ingest_program_output("mK"));
    EXPECT_EQ(terminal.snapshot().cursor, (CellPosition{1, 3}));
    EXPECT_EQ(terminal.snapshot().cells[6].foreground.value, 1);
    EXPECT_EQ(history_line_text(captured.lines[3]), U"IJ  ");
    EXPECT_EQ(history_line_text(terminal.history_snapshot().lines[3]), U"IJK ");
}

/** @brief Partial control and Unicode sequences retain parser state and preserve cell widths and
 * attributes. */
TEST(TerminalState, ChunkBoundariesPreserveMeaning) {
    TerminalState terminal({3, 8});
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[2;"));
    ASSERT_TRUE(terminal.ingest_program_output("3H\x1b[31;1m\xe7\x95"));
    ASSERT_TRUE(terminal.ingest_program_output("\x8c"));
    const auto screen = terminal.snapshot();
    ASSERT_EQ(screen.cells.size(), 24);
    EXPECT_EQ(screen.cells[10].text, U"界");
    EXPECT_EQ(screen.cells[10].width, 2);
    EXPECT_TRUE(screen.cells[10].bold);
    EXPECT_EQ(screen.cells[10].foreground.kind, TerminalColorKind::indexed);
    EXPECT_EQ(screen.cells[10].foreground.value, 1);
    EXPECT_EQ(screen.cursor, (CellPosition{1, 4}));
}

/** @brief UTF-8 continuation survives ASCII-led chunks and malformed sequences independently of
 * delivery boundaries. */
TEST(TerminalState, Utf8ContinuationHasOneOwner) {
    for (const std::string_view bytes : {"A\xe7\x95\x8cZ", "A\xe7.\x81\x1b[31mX\x1b[0m"}) {
        TerminalState whole({4, 8});
        ASSERT_TRUE(whole.ingest_program_output(bytes));
        const auto expected = whole.snapshot();
        for (std::size_t chunk_size = 1; chunk_size < bytes.size(); ++chunk_size) {
            TerminalState fragmented({4, 8});
            for (std::size_t offset = 0; offset < bytes.size(); offset += chunk_size) {
                ASSERT_TRUE(fragmented.ingest_program_output(bytes.substr(offset, chunk_size)));
            }
            EXPECT_TRUE(fragmented.snapshot().cells == expected.cells);
            EXPECT_EQ(fragmented.snapshot().cursor, expected.cursor);
        }
    }
}

/** @brief Malformed UTF-8 cannot make designated character sets depend on output chunk boundaries.
 */
TEST(TerminalState, MalformedUtf8PreservesDesignatedCharsetAcrossChunks) {
    constexpr std::string_view output{"\x1b\xff\xff(0\xffr", 7};
    TerminalState whole({4, 8});
    TerminalState fragmented({4, 8});
    ASSERT_TRUE(whole.ingest_program_output(output));
    ASSERT_TRUE(fragmented.ingest_program_output(output.substr(0, 3)));
    ASSERT_TRUE(fragmented.ingest_program_output(output.substr(3, 3)));
    ASSERT_TRUE(fragmented.ingest_program_output(output.substr(6)));
    const auto expected = whole.snapshot();
    const auto actual = fragmented.snapshot();
    EXPECT_EQ(actual.cells, expected.cells);
    ASSERT_GE(expected.cells.size(), 2);
    EXPECT_EQ(expected.cells[1].text, U"\u23bc");
}

/** @brief Split combining marks attach to narrow or wide rightmost glyphs before following output
 * wraps. */
TEST(TerminalState, RightEdgeCombiningPreservesPendingWrap) {
    for (const std::string_view bytes :
         {"1234567e\xcc\x81\x1b[31mX", "123456\xe7\x95\x8c\xcc\x81\x1b[31mX"}) {
        TerminalState whole({4, 8});
        TerminalState fragmented({4, 8});
        ASSERT_TRUE(whole.ingest_program_output(bytes));
        for (const char byte : bytes) {
            ASSERT_TRUE(fragmented.ingest_program_output(std::string_view(&byte, 1)));
        }
        const auto screen = fragmented.snapshot();
        EXPECT_TRUE(screen.cells == whole.snapshot().cells);
        EXPECT_EQ(screen.cursor, (CellPosition{1, 1}));
        EXPECT_EQ(screen.cells[8].text, U"X");
    }
}

/** @brief Oversized CSI numbers and argument lists remain bounded across delivery fragments. */
TEST(TerminalState, CsiArgumentsStayWithinParserStorage) {
    const std::string numbers = "\x1b[" + std::string(100, '9') + "mZ";
    std::string arguments = "\x1b[";
    for (int argument = 0; argument < 24; ++argument) {
        arguments += "0;";
    }
    arguments += "0mZ";
    for (const auto &bytes : {numbers, arguments}) {
        TerminalState whole({4, 8});
        TerminalState fragmented({4, 8});
        ASSERT_TRUE(whole.ingest_program_output(bytes));
        for (const char byte : bytes) {
            ASSERT_TRUE(fragmented.ingest_program_output(std::string_view(&byte, 1)));
        }
        EXPECT_TRUE(fragmented.snapshot().cells == whole.snapshot().cells);
        EXPECT_EQ(fragmented.snapshot().cursor, (CellPosition{0, 1}));
        EXPECT_EQ(fragmented.snapshot().cells[0].text, U"Z");
    }
}

/** @brief UTF-8 encoded C1 controls consume no cells and leave later erasures within the screen. */
TEST(TerminalState, EncodedControlCodepointKeepsCursorInBounds) {
    TerminalState terminal({4, 8});
    ASSERT_TRUE(terminal.ingest_program_output("A\xc2\x81"));
    auto screen = terminal.snapshot();
    EXPECT_EQ(screen.cursor, (CellPosition{0, 1}));
    EXPECT_EQ(screen.cells[0].text, U"A");

    ASSERT_TRUE(terminal.ingest_program_output("\x1b[31X"));
    screen = terminal.snapshot();
    EXPECT_EQ(screen.cursor, (CellPosition{0, 1}));
    EXPECT_EQ(screen.cells[0].text, U"A");
}

/** @brief Oversized forward cursor movements clamp to the active screen edge without signed
 * overflow. */
TEST(TerminalState, OversizedForwardMovementClampsToScreen) {
    TerminalState vertical({4, 8});
    ASSERT_TRUE(vertical.ingest_program_output("\x1b[4;1H\x1b[2147483646B"));
    EXPECT_EQ(vertical.snapshot().cursor, (CellPosition{3, 0}));

    TerminalState horizontal({4, 8});
    ASSERT_TRUE(horizontal.ingest_program_output("\x1b[1;8H\x1b[2147483646C"));
    EXPECT_EQ(horizontal.snapshot().cursor, (CellPosition{0, 7}));
}

/** @brief Oversized OSC command numbers stay unsupported and preserve following terminal text. */
TEST(TerminalState, OversizedOscCommandStaysUnknown) {
    TerminalState terminal({4, 8});
    ASSERT_TRUE(terminal.ingest_program_output("\x1b]2147483648;ignored\x07Z"));
    const auto screen = terminal.snapshot();
    EXPECT_EQ(screen.cursor, (CellPosition{0, 1}));
    EXPECT_EQ(screen.cells[0].text, U"Z");
}

/** @brief REP without a preceding graphic character is ignored instead of looping forever. */
TEST(TerminalState, RepeatWithoutGlyphIsIgnored) {
    TerminalState terminal({4, 8});
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[2147483646b"));
    EXPECT_EQ(terminal.snapshot().cursor, (CellPosition{0, 0}));
}

/** @brief Cursor queries observe preceding output and queue replies only after complete query
 * sequences. */
TEST(TerminalState, QueriesPreserveStreamOrder) {
    TerminalState terminal({3, 8});
    ASSERT_TRUE(terminal.ingest_program_output("abc\x1b[6"));
    EXPECT_TRUE(terminal.take_program_replies().empty());
    ASSERT_TRUE(terminal.ingest_program_output("n\rZ\x1b[6n"));
    EXPECT_EQ(terminal.take_program_replies(), "\x1b[1;4R\x1b[1;2R");
    EXPECT_TRUE(terminal.take_program_replies().empty());
}

/** @brief Alternate screens restore primary content while bounded history and resize retain
 * explicit state. */
TEST(TerminalState, ScreensHistoryAndResizeHaveSeparateState) {
    TerminalState terminal({2, 5}, 1);
    ASSERT_TRUE(terminal.ingest_program_output("one\r\ntwo\r\nthree\r\nfour"));
    auto screen = terminal.snapshot();
    EXPECT_EQ(screen.history_lines, 1);
    EXPECT_TRUE(screen.history_gap);
    EXPECT_FALSE(screen.alternate_screen);
    const auto primary = screen.cells;
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049h\x1b[2Jalt"));
    EXPECT_TRUE(terminal.snapshot().alternate_screen);
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049l"));
    EXPECT_EQ(terminal.snapshot().cells, primary);
    ASSERT_TRUE(terminal.resize({3, 8}));
    EXPECT_EQ(terminal.snapshot().size, (CellSize{3, 8}));
    EXPECT_EQ(terminal.snapshot().cells.size(), 24);
    const auto revision = terminal.snapshot().revision;
    const auto invalid = terminal.resize({0, 8});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(terminal.snapshot().revision, revision);
}
/** @brief Excessive query replies mark incomplete state and close further parser admission while
 * preserving the bounded reply prefix. */
TEST(TerminalState, ReplyCapacityFailureIsExplicit) {
    TerminalState terminal({2, 5});
    std::string queries;
    for (int query = 0; query < 15000; ++query) {
        queries += "\x1b[6n";
    }
    const auto overflow = terminal.ingest_program_output(queries);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().code, TmuxErrorCode::protocol);
    EXPECT_FALSE(terminal.snapshot().complete);
    const auto revision = terminal.snapshot().revision;
    EXPECT_FALSE(terminal.ingest_program_output("changed"));
    EXPECT_EQ(terminal.snapshot().revision, revision);
    EXPECT_LE(terminal.take_program_replies().size(), 65536);
}
} // namespace tmux_cxx::terminal
