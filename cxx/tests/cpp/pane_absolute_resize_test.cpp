#include <tmux_cxx/pane/operations/resize_pane_to.hpp>
#include <tmux_cxx/server/server.hpp>

#include "platform/posix/owned_fd.hpp"
#include "protocol/native/framing.hpp"
#include "protocol/native/operation_registry.hpp"
#include "window/layout.hpp"

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <limits>
#include <unistd.h>

namespace tmux_cxx {
namespace {
/** @brief Compare one pane's position and dimensions without depending on tree traversal. */
void expect_geometry(const WindowLayout &layout, PaneId pane, std::uint32_t top, std::uint32_t left,
                     terminal::CellSize size) {
    const auto geometry = layout.pane(pane);
    ASSERT_TRUE(geometry);
    EXPECT_EQ(geometry->top, top);
    EXPECT_EQ(geometry->left, left);
    EXPECT_EQ(geometry->size.rows, size.rows);
    EXPECT_EQ(geometry->size.columns, size.columns);
}
} // namespace

/** @brief Size a final child through its nearest matching ancestors and clamp at recursive minima.
 */
TEST(PaneAbsoluteResize, NearestAncestorsAndLastChildClamping) {
    WindowLayout layout(PaneId{1}, {24, 80});
    ASSERT_TRUE(layout.split(PaneId{1}, PaneId{2}, PaneSplitOrientation::left_right));
    ASSERT_TRUE(layout.split(PaneId{2}, PaneId{3}, PaneSplitOrientation::top_bottom));
    EXPECT_EQ(layout.resize_pane_to(PaneId{3}, 30, 8), true);
    expect_geometry(layout, PaneId{1}, 0, 0, {24, 49});
    expect_geometry(layout, PaneId{2}, 0, 50, {15, 30});
    expect_geometry(layout, PaneId{3}, 16, 50, {8, 30});
    EXPECT_EQ(layout.resize_pane_to(PaneId{3}, 30, 8), false);
    EXPECT_EQ(layout.resize_pane_to(PaneId{1}, std::nullopt, 10), false);
    expect_geometry(layout, PaneId{1}, 0, 0, {24, 49});
    const auto maximum = static_cast<std::uint32_t>(std::numeric_limits<int>::max());
    EXPECT_EQ(layout.resize_pane_to(PaneId{3}, maximum, maximum), true);
    expect_geometry(layout, PaneId{1}, 0, 0, {24, 1});
    expect_geometry(layout, PaneId{2}, 0, 2, {1, 78});
    expect_geometry(layout, PaneId{3}, 2, 2, {22, 78});
    EXPECT_EQ(layout.resize_pane_to(PaneId{3}, 1, 1), true);
    expect_geometry(layout, PaneId{1}, 0, 0, {24, 78});
    expect_geometry(layout, PaneId{2}, 0, 79, {22, 1});
    expect_geometry(layout, PaneId{3}, 23, 79, {1, 1});
    EXPECT_EQ(layout.size().rows, 24);
    EXPECT_EQ(layout.size().columns, 80);
}

/** @brief Reject the complete invalid request before either axis changes and preserve singleton
 * geometry. */
TEST(PaneAbsoluteResize, InvalidRequestsHaveNoEffects) {
    Server server;
    const auto session = server.create_session("absolute-invalid", "/bin/cat");
    ASSERT_TRUE(session);
    const auto singleton = server.resize_pane_to(session->pane, 40, 12);
    ASSERT_TRUE(singleton);
    EXPECT_EQ(singleton->columns, 80U);
    EXPECT_EQ(singleton->rows, 24U);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto before = server.window(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    ASSERT_TRUE(before);
    ASSERT_TRUE(copy_before);
    const auto too_large = static_cast<std::uint32_t>(std::numeric_limits<int>::max()) + 1U;
    const std::array<std::pair<std::optional<std::uint32_t>, std::optional<std::uint32_t>>, 5>
        invalid{{{std::nullopt, std::nullopt}, {0, 12}, {50, 0}, {too_large, 12}, {50, too_large}}};
    for (const auto &[columns, rows] : invalid) {
        const auto rejected = server.resize_pane_to(session->pane, columns, rows);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
        EXPECT_EQ(server.window(session->window)->revision, before->revision);
        const auto panes = server.panes(session->window);
        ASSERT_TRUE(panes);
        EXPECT_EQ(panes->front().columns, 40U);
        EXPECT_EQ(panes->front().rows, 24U);
        const auto copy_after = server.copy_mode(session->pane);
        ASSERT_TRUE(copy_after);
        ASSERT_TRUE(copy_after->mode);
        EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
        EXPECT_TRUE(copy_after->mode->selection);
    }
    const auto missing = server.resize_pane_to(PaneId{999}, 10);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(server.window(session->window)->revision, before->revision);
}

/** @brief Commit both axes once in a shared window while preserving selection, unrelated windows,
 * and preset intent. */
TEST(PaneAbsoluteResize, SharedWindowCommitsBothAxesOnce) {
    Server server;
    const auto session = server.create_session("absolute-owner", "/bin/cat");
    const auto other = server.create_session("absolute-linked", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.link_window(session->window, other->id, 7));
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto third = server.split_pane(second->id, PaneSplitOrientation::top_bottom, "/bin/cat");
    ASSERT_TRUE(third);
    ASSERT_TRUE(server.enter_copy_mode(third->id));
    ASSERT_TRUE(server.begin_copy_selection(third->id));
    const auto before = server.window(session->window);
    const auto independent = server.window(other->window);
    ASSERT_TRUE(before);
    ASSERT_TRUE(independent);
    const auto resized = server.resize_pane_to(third->id, 30, 8);
    ASSERT_TRUE(resized);
    EXPECT_EQ((std::array{resized->top, resized->left, resized->rows, resized->columns}),
              (std::array<std::uint32_t, 4>{16, 50, 8, 30}));
    EXPECT_EQ(resized->revision, before->revision + 1);
    EXPECT_EQ(server.window(session->window)->pane, third->id);
    EXPECT_EQ(server.window(other->window)->revision, independent->revision);
    EXPECT_FALSE(server.copy_mode(third->id)->mode->selection);
    ASSERT_TRUE(server.begin_copy_selection(third->id));
    const auto copy_before_noop = server.copy_mode(third->id);
    const auto noop = server.resize_pane_to(third->id, 30, 8);
    ASSERT_TRUE(noop);
    EXPECT_EQ(noop->revision, resized->revision);
    const auto copy_after_noop = server.copy_mode(third->id);
    ASSERT_TRUE(copy_after_noop);
    ASSERT_TRUE(copy_after_noop->mode);
    EXPECT_TRUE(copy_after_noop->mode->selection);
    EXPECT_EQ(copy_after_noop->display_revision, copy_before_noop->display_revision);
    ASSERT_TRUE(server.next_layout(session->window));
    EXPECT_EQ(server.panes(session->window)->front().rows, 8U);
    EXPECT_EQ(server.panes(session->window)->front().columns, 80U);
    const auto sessions = server.sessions();
    const auto linked = std::ranges::find(sessions, other->id, &SessionSnapshot::id);
    ASSERT_NE(linked, sessions.end());
    EXPECT_EQ(linked->window, other->window);
    const auto memberships = server.window_links(other->id);
    ASSERT_TRUE(memberships);
    EXPECT_NE(std::ranges::find(*memberships, session->window, &WindowLinkSnapshot::window),
              memberships->end());
}

/** @brief A later real PTY failure preserves both-axis geometry, revisions, frozen selection, and
 * preset intent until retry. */
TEST(PaneAbsoluteResize, FailedPreparationPreservesState) {
    Server server;
    const auto session = server.create_session("absolute-failure", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto before = server.window(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    ASSERT_TRUE(before);
    ASSERT_TRUE(copy_before);
    const auto descriptors = server.pane_pty_descriptors();
    const auto poisoned =
        std::ranges::find(descriptors, second->id, &std::pair<PaneId, int>::first);
    ASSERT_NE(poisoned, descriptors.end());
    posix::OwnedFd saved{::dup(poisoned->second)};
    posix::OwnedFd non_terminal{::open("/dev/null", O_RDWR | O_CLOEXEC)};
    ASSERT_GE(saved.get(), 0);
    ASSERT_GE(non_terminal.get(), 0);
    ASSERT_EQ(::dup3(non_terminal.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    const auto rejected = server.resize_pane_to(session->pane, 50, 12);
    EXPECT_EQ(::dup3(saved.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::io);
    EXPECT_EQ(server.window(session->window)->revision, before->revision);
    EXPECT_EQ(server.panes(session->window)->front().columns, 40U);
    const auto copy_after = server.copy_mode(session->pane);
    ASSERT_TRUE(copy_after);
    ASSERT_TRUE(copy_after->mode);
    ASSERT_TRUE(copy_after->mode->selection);
    EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
    EXPECT_EQ(copy_after->mode->selection->anchor, copy_before->mode->selection->anchor);
    EXPECT_EQ(copy_after->mode->selection->end, copy_before->mode->selection->end);
    EXPECT_EQ(copy_after->mode->lines, copy_before->mode->lines);
    const auto retried = server.resize_pane_to(session->pane, 50, 12);
    ASSERT_TRUE(retried);
    EXPECT_EQ(retried->columns, 50U);
    EXPECT_EQ(retried->rows, 24U);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
    ASSERT_TRUE(server.next_layout(session->window));
    EXPECT_EQ(server.panes(session->window)->front().rows, 12U);
}

/** @brief Decode all dimension masks in columns-before-rows order and reject malformed or empty
 * requests before effects. */
TEST(PaneAbsoluteResize, NativePresenceMasksPreserveValidationBoundary) {
    namespace native = protocol::native;
    Server server;
    const auto session = server.create_session("absolute-wire", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto third = server.split_pane(second->id, PaneSplitOrientation::top_bottom, "/bin/cat");
    ASSERT_TRUE(third);
    native::OperationRegistry registry;
    ASSERT_TRUE(registry.add<ResizePaneTo>());
    auto catalog = std::move(registry).freeze();
    ASSERT_TRUE(catalog);
    for (std::uint16_t mask = 0; mask <= 3; ++mask) {
        native::NativePayloadWriter request;
        request.u64(third->id.value);
        request.u16(mask);
        if ((mask & 1U) != 0) {
            request.u32(30);
        }
        if ((mask & 2U) != 0) {
            request.u32(8);
        }
        native::NativePayloadReader reader(request.bytes);
        const auto decoded = ResizePaneTo::read(reader);
        reader.require_end();
        EXPECT_EQ(decoded.pane, third->id);
        EXPECT_EQ(decoded.columns,
                  (mask & 1U) != 0 ? std::optional<std::uint32_t>{30} : std::nullopt);
        EXPECT_EQ(decoded.rows, (mask & 2U) != 0 ? std::optional<std::uint32_t>{8} : std::nullopt);
        const auto before = server.window(session->window)->revision;
        const auto reply = catalog->invoke(ResizePaneTo::description.id, server, request.bytes);
        if (mask == 0) {
            ASSERT_FALSE(reply);
            EXPECT_EQ(reply.error().code, TmuxErrorCode::invalid_argument);
            EXPECT_EQ(server.window(session->window)->revision, before);
        } else {
            ASSERT_TRUE(reply);
            ASSERT_TRUE(std::holds_alternative<native::Bytes>(*reply));
            native::NativePayloadReader response(std::get<native::Bytes>(*reply));
            const auto pane = response.pane();
            response.require_end();
            EXPECT_EQ(pane.id, third->id);
            EXPECT_EQ(pane.window, session->window);
            EXPECT_EQ(pane.columns, 30U);
            EXPECT_EQ(pane.rows, mask == 1 ? 11U : 8U);
        }
    }
    const auto before = server.window(session->window)->revision;
    for (const auto mask :
         {std::uint16_t{1}, std::uint16_t{2}, std::uint16_t{3}, std::uint16_t{4}}) {
        native::NativePayloadWriter request;
        request.u64(third->id.value);
        request.u16(mask);
        if (mask == 3) {
            request.u32(50);
        }
        const auto rejected = catalog->invoke(ResizePaneTo::description.id, server, request.bytes);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::protocol);
        EXPECT_EQ(server.window(session->window)->revision, before);
    }
    native::NativePayloadWriter zero;
    zero.u64(third->id.value);
    zero.u16(1);
    zero.u32(0);
    const auto rejected = catalog->invoke(ResizePaneTo::description.id, server, zero.bytes);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(server.window(session->window)->revision, before);
    EXPECT_EQ(server.panes(session->window)->back().columns, 30U);
    EXPECT_EQ(server.panes(session->window)->back().rows, 8U);
}
} // namespace tmux_cxx
