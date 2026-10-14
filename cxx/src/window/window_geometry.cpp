#include "window/window.hpp"

#include <algorithm>
#include <stdexcept>

namespace tmux_cxx {
std::vector<PaneGeometry> window_pane_geometries(const WindowLayout &visible,
                                                 const std::optional<WindowZoom> &zoom) {
    if (!zoom) {
        return visible.panes();
    }
    auto geometries = zoom->saved_layout.panes();
    const auto target = std::ranges::find(geometries, zoom->pane, &PaneGeometry::pane);
    const auto visible_target = visible.pane(zoom->pane);
    if (target == geometries.end() || !visible_target) {
        throw std::logic_error("zoom target is absent from its visible or saved partition");
    }
    *target = *visible_target;
    return geometries;
}

const WindowLayout &Window::unzoomed_layout() const { return zoom ? zoom->saved_layout : layout; }

std::optional<PaneGeometry> Window::pane_geometry(PaneId pane) const {
    const auto visible = layout.pane(pane);
    return visible || !zoom ? visible : zoom->saved_layout.pane(pane);
}

std::vector<PaneGeometry> Window::pane_geometries() const {
    return window_pane_geometries(layout, zoom);
}
} // namespace tmux_cxx
