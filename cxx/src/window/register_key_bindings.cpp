#include "window/register_key_bindings.hpp"

#include "window/operations/next_layout_key_binding.hpp"

namespace tmux_cxx {
Result<void> register_window_key_bindings(key_table::KeyBindingRegistry &registry) {
    return registry.add<NextLayoutKeyBinding>();
}
} // namespace tmux_cxx
