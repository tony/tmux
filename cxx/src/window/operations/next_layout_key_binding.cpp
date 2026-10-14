#include "window/operations/next_layout_key_binding.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
NextLayoutKeyBinding::execute(key_table::KeyBindingInvocation &invocation) {
    if (auto arranged = NextLayout::execute(invocation.server, {invocation.selection.window});
        !arranged) {
        return std::unexpected(arranged.error());
    }
    return key_table::KeyBindingEffect::window_layout_changed;
}
} // namespace tmux_cxx
