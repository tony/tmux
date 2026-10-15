#include "pane/pane.hpp"

#include <utility>

namespace tmux_cxx {
PaneScreenSnapshot Pane::screen_snapshot() const {
    if (copy_mode) {
        auto screen = copy_mode->view.screen_snapshot();
        screen.revision = display_revision();
        return screen;
    }
    auto base = terminal.snapshot();
    return {base.size,     base.cursor,        base.cursor_visible,
            base.complete, display_revision(), std::move(base.cells)};
}

void Pane::touch_copy_display() noexcept {
    ++display_revision_;
    displayed_copy_mode_ = copy_mode.has_value();
    displayed_source_revision_ = copy_mode ? copy_mode->view.state().revision : terminal.revision();
}

std::uint64_t Pane::display_revision() const noexcept {
    const auto source = copy_mode ? copy_mode->view.state().revision : terminal.revision();
    if (source != displayed_source_revision_ || copy_mode.has_value() != displayed_copy_mode_) {
        ++display_revision_;
        displayed_source_revision_ = source;
        displayed_copy_mode_ = copy_mode.has_value();
    }
    return display_revision_;
}
} // namespace tmux_cxx
