#include "register_operations.hpp"

#include <tmux_cxx/window/operations/create_window.hpp>
#include <tmux_cxx/window/operations/next_layout.hpp>
#include <tmux_cxx/window/operations/previous_layout.hpp>
#include <tmux_cxx/window/operations/read_window.hpp>
#include <tmux_cxx/window/operations/read_window_layout.hpp>
#include <tmux_cxx/window/operations/read_window_options.hpp>
#include <tmux_cxx/window/operations/read_window_zoom.hpp>
#include <tmux_cxx/window/operations/rename_window.hpp>
#include <tmux_cxx/window/operations/select_layout.hpp>
#include <tmux_cxx/window/operations/set_window_option.hpp>

namespace tmux_cxx {
Result<void> register_window_operations(protocol::native::OperationRegistry &registry) {
    if (auto registration = registry.add<ReadWindow>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<ReadWindowLayout>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<CreateWindow>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<RenameWindow>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SelectLayout>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<NextLayout>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<PreviousLayout>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SetWindowOption>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<ReadWindowOptions>(); !registration) {
        return registration;
    }
    return registry.add<ReadWindowZoom>();
}
} // namespace tmux_cxx
