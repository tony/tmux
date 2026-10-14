#include "window/register_commands.hpp"
#include "window/operations/new_window_command.hpp"
#include "window/operations/next_layout_command.hpp"
#include "window/operations/previous_layout_command.hpp"
#include "window/operations/rename_window_command.hpp"
#include "window/operations/select_layout_command.hpp"
#include "window/operations/set_window_option_command.hpp"

namespace tmux_cxx {
Result<void> register_window_commands(commands::CommandRegistry &registry) {
    if (auto registration = registry.add<NewWindowCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<RenameWindowCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SelectLayoutCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<NextLayoutCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<PreviousLayoutCommand>(); !registration) {
        return registration;
    }
    return registry.add<SetWindowOptionCommand>();
}
} // namespace tmux_cxx
