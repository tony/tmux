#include "pane/operations/toggle_pane_zoom_key_binding.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
TogglePaneZoomKeyBinding::execute(key_table::KeyBindingInvocation &invocation) {
    if (auto toggled = TogglePaneZoom::execute(invocation.server, {invocation.selection.pane});
        !toggled) {
        return std::unexpected(toggled.error());
    }
    return key_table::KeyBindingEffect::window_layout_changed;
}
} // namespace tmux_cxx
