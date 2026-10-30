#include "register_commands.hpp"

#include "operations/copy_mode_command.hpp"
#include "operations/list_panes_command.hpp"
#include "operations/resize_pane_command.hpp"
#include "operations/select_pane_command.hpp"
#include "operations/send_keys_command.hpp"
#include "operations/send_prefix_command.hpp"
#include "operations/split_window_command.hpp"

namespace tmux_cxx {
Result<void> register_pane_commands(commands::CommandRegistry &registry) {
    if (auto registration = registry.add<ListPanesCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SplitWindowCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SelectPaneCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<ResizePaneCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<CopyModeCommand>(); !registration) {
        return registration;
    }
    if (auto registration = registry.add<SendKeysCommand>(); !registration) {
        return registration;
    }
    return registry.add<SendPrefixCommand>();
}
} // namespace tmux_cxx
