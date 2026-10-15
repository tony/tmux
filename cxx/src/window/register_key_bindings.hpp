#pragma once

#include "key_table/key_binding_registry.hpp"

namespace tmux_cxx {
/** @brief Register stock window creation and layout keys with their shared typed operations. */
Result<void> register_window_key_bindings(key_table::KeyBindingRegistry &registry);
} // namespace tmux_cxx
