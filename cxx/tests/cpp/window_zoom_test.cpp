#include <tmux_cxx/pane/operations/select_pane.hpp>
#include <tmux_cxx/pane/operations/split_pane.hpp>
#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/window/operations/read_window_zoom.hpp>

#include "platform/posix/owned_fd.hpp"
#include "protocol/native/framing.hpp"
#include "protocol/native/operation_registry.hpp"
#include "window/window_size.hpp"
#include "window/window_zoom_native_codec.hpp"

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

namespace tmux_cxx {
/** @brief Zoom a shared window without dropping hidden membership, then restore its exact partition
 * and selection. */
TEST(WindowZoom, SharedMembershipGeometryAndSingletonNoop) {
    Server server;
    const auto session = server.create_session("zoom-owner", "/bin/cat");
    const auto other = server.create_session("zoom-linked", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    const auto initial = server.window_zoom(session->window);
    ASSERT_TRUE(initial);
    EXPECT_EQ(initial->server_instance, server.server_instance());
    EXPECT_EQ(initial->window, session->window);
    EXPECT_FALSE(initial->pane);
    const auto singleton = server.toggle_pane_zoom(session->pane);
    ASSERT_TRUE(singleton);
    EXPECT_FALSE(singleton->pane);
    EXPECT_EQ(singleton->revision, initial->revision);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto link = server.link_window(session->window, other->id, 7);
    ASSERT_TRUE(link);
    ASSERT_TRUE(server.select_window(link->id));
    const auto before = server.panes(session->window);
    ASSERT_TRUE(before);
    const auto zoomed = server.toggle_pane_zoom(session->pane);
    ASSERT_TRUE(zoomed);
    EXPECT_EQ(zoomed->pane, session->pane);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    const auto panes = server.panes(session->window);
    ASSERT_TRUE(panes);
    ASSERT_EQ(panes->size(), 2U);
    EXPECT_EQ(panes->front().id, session->pane);
    EXPECT_EQ(panes->front().columns, 80U);
    EXPECT_EQ(panes->front().rows, 24U);
    EXPECT_EQ(panes->front().left, 0U);
    EXPECT_EQ(panes->back().id, second->id);
    EXPECT_EQ(panes->back().columns, before->back().columns);
    EXPECT_EQ(panes->back().left, before->back().left);
    EXPECT_EQ(server.read_pane_text(session->pane)->columns, 80U);
    EXPECT_EQ(server.read_pane_text(second->id)->columns, before->back().columns);
    EXPECT_EQ(server.sessions().back().pane, session->pane);
    const auto unzoomed = server.toggle_pane_zoom(second->id);
    ASSERT_TRUE(unzoomed);
    EXPECT_FALSE(unzoomed->pane);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    const auto restored = server.panes(session->window);
    ASSERT_TRUE(restored);
    for (std::size_t index = 0; index < before->size(); ++index) {
        EXPECT_EQ((*restored)[index].id, (*before)[index].id);
        EXPECT_EQ((*restored)[index].top, (*before)[index].top);
        EXPECT_EQ((*restored)[index].left, (*before)[index].left);
        EXPECT_EQ((*restored)[index].rows, (*before)[index].rows);
        EXPECT_EQ((*restored)[index].columns, (*before)[index].columns);
    }
    const auto missing = server.toggle_pane_zoom(PaneId{999});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
}

/** @brief Retain current-pane zoom and hidden copy state while explicit preservation transfers
 * existing zoom to another pane. */
TEST(WindowZoom, SelectionAndCopyModeOwnership) {
    Server server;
    const auto session = server.create_session("zoom-selection", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.enter_copy_mode(second->id));
    ASSERT_TRUE(server.begin_copy_selection(second->id));
    const auto hidden_before = server.copy_mode(second->id);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    const auto hidden_after = server.copy_mode(second->id);
    ASSERT_TRUE(hidden_after);
    EXPECT_TRUE(hidden_after->mode->selection);
    EXPECT_EQ(hidden_after->display_revision, hidden_before->display_revision);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto zoomed = server.window_zoom(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    ASSERT_TRUE(server.select_pane(session->pane));
    ASSERT_TRUE(server.select_pane(session->pane, true));
    EXPECT_EQ(server.window_zoom(session->window)->revision, zoomed->revision);
    EXPECT_EQ(server.copy_mode(session->pane)->display_revision, copy_before->display_revision);
    const auto selected = server.select_pane(second->id, true);
    ASSERT_TRUE(selected);
    EXPECT_EQ(selected->columns, 80U);
    EXPECT_EQ(server.window_zoom(session->window)->pane, second->id);
    EXPECT_FALSE(server.copy_mode(second->id)->mode->selection);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
    ASSERT_TRUE(server.select_pane(session->pane));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.panes(session->window)->front().columns, 40U);
    ASSERT_TRUE(server.select_pane(second->id, true));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
}

/** @brief Resize the full saved partition before restoring zoom, retaining its minima and
 * named-layout intent. */
TEST(WindowZoom, WindowSizingRestoresZoomAndSavedPartition) {
    Server server;
    const auto session = server.create_session("zoom-size", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.split_pane(second->id, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(LatestClientWindowSize::apply_to_window(server, session->window, {30, 100}));
    EXPECT_EQ(server.window_zoom(session->window)->pane, session->pane);
    const auto panes = server.panes(session->window);
    ASSERT_TRUE(panes);
    EXPECT_EQ(panes->front().columns, 100U);
    EXPECT_EQ(panes->front().rows, 30U);
    EXPECT_EQ((*panes)[1].columns, 33U);
    EXPECT_EQ((*panes)[2].columns, 32U);
    EXPECT_EQ(server.read_pane_text((*panes)[1].id)->columns, 33U);
    const auto before_noop = server.window_zoom(session->window)->revision;
    ASSERT_TRUE(LatestClientWindowSize::apply_to_window(server, session->window, {30, 100}));
    EXPECT_EQ(server.window_zoom(session->window)->revision, before_noop);
    ASSERT_TRUE(server.next_layout(session->window));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.panes(session->window)->front().rows, 10U);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(LatestClientWindowSize::apply_to_window(server, session->window, {1, 1}));
    EXPECT_EQ(server.window(session->window)->rows, 5U);
    EXPECT_EQ(server.panes(session->window)->front().rows, 5U);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    EXPECT_EQ(server.panes(session->window)->front().rows, 1U);
}

/** @brief Ordinary admitted mutations unzoom while invalid dimensions preserve the saved partition
 * and zoom target. */
TEST(WindowZoom, OrdinaryMutationsAndInvalidRequests) {
    Server server;
    const auto session = server.create_session("zoom-mutations", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    const auto before = server.window_zoom(session->window);
    const auto noop = server.resize_pane(second->id, PaneResizeDirection::left, 0);
    ASSERT_TRUE(noop);
    EXPECT_EQ(noop->columns, second->columns);
    EXPECT_EQ(server.window_zoom(session->window)->pane, before->pane);
    EXPECT_EQ(noop->revision, before->revision);
    ASSERT_FALSE(server.resize_pane_to(second->id, 0));
    EXPECT_EQ(server.window_zoom(session->window)->pane, before->pane);
    EXPECT_EQ(server.window_zoom(session->window)->revision, before->revision);
    ASSERT_TRUE(server.resize_pane_to(second->id, 30));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.panes(session->window)->back().columns, 30U);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(server.resize_pane(second->id, PaneResizeDirection::left, 1));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(server.split_pane(second->id, PaneSplitOrientation::top_bottom, "/bin/cat"));
    EXPECT_FALSE(server.window_zoom(session->window)->pane);
    EXPECT_EQ(server.panes(session->window)->size(), 3U);
}

/** @brief A real later PTY failure preserves selection and copy state, and final membership removal
 * retires every hidden pane. */
TEST(WindowZoom, FailedPreparationAndHiddenPaneRetirement) {
    Server server;
    const auto session = server.create_session("zoom-failure", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto before = server.window_zoom(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    const auto descriptors = server.pane_pty_descriptors();
    const auto poisoned =
        std::ranges::find(descriptors, second->id, &std::pair<PaneId, int>::first);
    ASSERT_NE(poisoned, descriptors.end());
    posix::OwnedFd saved{::dup(poisoned->second)};
    posix::OwnedFd non_terminal{::open("/dev/null", O_RDWR | O_CLOEXEC)};
    ASSERT_GE(saved.get(), 0);
    ASSERT_GE(non_terminal.get(), 0);
    ASSERT_EQ(::dup3(non_terminal.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    const auto rejected = server.select_pane(second->id, true);
    EXPECT_EQ(::dup3(saved.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::io);
    EXPECT_EQ(server.window_zoom(session->window)->pane, before->pane);
    EXPECT_EQ(server.window_zoom(session->window)->revision, before->revision);
    EXPECT_EQ(server.window(session->window)->pane, session->pane);
    EXPECT_EQ(server.panes(session->window)->front().columns, 80U);
    EXPECT_EQ(server.copy_mode(session->pane)->display_revision, copy_before->display_revision);
    EXPECT_TRUE(server.copy_mode(session->pane)->mode->selection);
    ASSERT_TRUE(server.select_pane(second->id, true));
    EXPECT_EQ(server.window_zoom(session->window)->pane, second->id);
    ASSERT_TRUE(server.kill_session(session->id));
    EXPECT_TRUE(server.pane_pty_descriptors().empty());
    EXPECT_FALSE(server.read_pane_text(session->pane));
    EXPECT_FALSE(server.read_pane_text(second->id));
    const auto missing = server.window_zoom(session->window);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
}

/** @brief Preserve legacy pane-selection requests and accept only a closed optional
 * zoom-preservation flag. */
TEST(WindowZoom, SelectionWireFlagIsBackwardCompatibleAndClosed) {
    namespace native = protocol::native;
    for (const auto flag : {std::optional<std::uint16_t>{}, std::optional<std::uint16_t>{0},
                            std::optional<std::uint16_t>{1}}) {
        native::NativePayloadWriter request;
        request.u64(7);
        if (flag) {
            request.u16(*flag);
        }
        native::NativePayloadReader reader(request.bytes);
        const auto decoded = SelectPane::read(reader);
        reader.require_end();
        EXPECT_EQ(decoded.pane, PaneId{7});
        EXPECT_EQ(decoded.preserve_zoom, flag == 1);
    }
    native::NativePayloadWriter invalid;
    invalid.u64(7);
    invalid.u16(2);
    native::NativePayloadReader invalid_reader(invalid.bytes);
    EXPECT_THROW(SelectPane::read(invalid_reader), std::invalid_argument);
    native::NativePayloadWriter truncated;
    truncated.u64(7);
    truncated.bytes.push_back(1);
    native::NativePayloadReader truncated_reader(truncated.bytes);
    EXPECT_THROW(SelectPane::read(truncated_reader), std::invalid_argument);
}

/** @brief Start a zoomed new pane at full window size and preserve legacy split requests with a
 * closed optional flag. */
TEST(WindowZoom, SplitCanAlwaysZoomNewPane) {
    namespace native = protocol::native;
    Server server;
    const auto session = server.create_session("zoom-new-pane", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat", true);
    ASSERT_TRUE(second);
    EXPECT_EQ(second->columns, 80U);
    EXPECT_EQ(second->rows, 24U);
    EXPECT_EQ(server.read_pane_text(second->id)->columns, 80U);
    EXPECT_EQ(server.window_zoom(session->window)->pane, second->id);
    EXPECT_EQ(server.panes(session->window)->front().columns, 40U);
    const auto third =
        server.split_pane(session->pane, PaneSplitOrientation::top_bottom, "/bin/cat", true);
    ASSERT_TRUE(third);
    EXPECT_EQ(third->columns, 80U);
    EXPECT_EQ(server.window_zoom(session->window)->pane, third->id);
    ASSERT_TRUE(server.toggle_pane_zoom(third->id));
    EXPECT_EQ(server.panes(session->window)->size(), 3U);
    EXPECT_EQ(server.read_pane_text(third->id)->columns, 40U);
    EXPECT_EQ(server.read_pane_text(third->id)->rows, 11U);
    native::OperationRegistry registry;
    ASSERT_TRUE(registry.add<SplitPane>());
    auto catalog = std::move(registry).freeze();
    ASSERT_TRUE(catalog);
    const auto before = server.window_zoom(session->window)->revision;
    for (const auto flag : {std::uint16_t{2}, std::uint16_t{3}}) {
        native::NativePayloadWriter request;
        request.u64(session->pane.value);
        request.u16(std::to_underlying(PaneSplitOrientation::left_right));
        request.string("/bin/cat");
        request.u16(flag);
        const auto rejected = catalog->invoke(SplitPane::description.id, server, request.bytes);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::protocol);
        EXPECT_EQ(server.window_zoom(session->window)->revision, before);
        EXPECT_EQ(server.panes(session->window)->size(), 3U);
    }
    for (const auto flag : {std::optional<std::uint16_t>{}, std::optional<std::uint16_t>{0},
                            std::optional<std::uint16_t>{1}}) {
        native::NativePayloadWriter request;
        request.u64(session->pane.value);
        request.u16(std::to_underlying(PaneSplitOrientation::left_right));
        request.string("/bin/cat");
        if (flag) {
            request.u16(*flag);
        }
        native::NativePayloadReader reader(request.bytes);
        const auto decoded = SplitPane::read(reader);
        reader.require_end();
        EXPECT_EQ(decoded.pane, session->pane);
        EXPECT_EQ(decoded.command, "/bin/cat");
        EXPECT_EQ(decoded.zoom_new_pane, flag == 1);
    }
}

/** @brief Share an owner-qualified zoom reply codec and reject malformed mutation payloads before
 * changing the window. */
TEST(WindowZoom, NativeZoomOperationsAndSnapshotValidation) {
    namespace native = protocol::native;
    Server server;
    const auto session = server.create_session("zoom-wire", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    native::OperationRegistry registry;
    ASSERT_TRUE(registry.add<TogglePaneZoom>());
    ASSERT_TRUE(registry.add<ReadWindowZoom>());
    auto catalog = std::move(registry).freeze();
    ASSERT_TRUE(catalog);
    native::NativePayloadWriter request;
    request.u64(session->pane.value);
    const auto reply = catalog->invoke(TogglePaneZoom::description.id, server, request.bytes);
    ASSERT_TRUE(reply);
    ASSERT_TRUE(std::holds_alternative<native::Bytes>(*reply));
    native::NativePayloadReader response(std::get<native::Bytes>(*reply));
    const auto snapshot = read_window_zoom_snapshot(response);
    EXPECT_EQ(snapshot.server_instance, server.server_instance());
    EXPECT_EQ(snapshot.window, session->window);
    EXPECT_EQ(snapshot.pane, session->pane);
    native::NativePayloadWriter query;
    query.u64(session->window.value);
    const auto queried = catalog->invoke(ReadWindowZoom::description.id, server, query.bytes);
    ASSERT_TRUE(queried);
    ASSERT_TRUE(std::holds_alternative<native::Bytes>(*queried));
    EXPECT_EQ(std::get<native::Bytes>(*queried), std::get<native::Bytes>(*reply));
    request.u16(1);
    const auto malformed = catalog->invoke(TogglePaneZoom::description.id, server, request.bytes);
    ASSERT_FALSE(malformed);
    EXPECT_EQ(malformed.error().code, TmuxErrorCode::protocol);
    EXPECT_EQ(server.window_zoom(session->window)->revision, snapshot.revision);
    native::NativePayloadWriter invalid;
    invalid.string(server.server_instance());
    invalid.u64(session->window.value);
    invalid.u16(2);
    native::NativePayloadReader invalid_reader(invalid.bytes);
    EXPECT_THROW(read_window_zoom_snapshot(invalid_reader), std::invalid_argument);
}
} // namespace tmux_cxx
