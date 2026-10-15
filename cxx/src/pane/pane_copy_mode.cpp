#include "pane/pane.hpp"

#include <memory>
#include <utility>

namespace tmux_cxx {
Result<bool> Pane::append_command_output(std::string_view bytes, WindowModeKeys keys) {
    if (!valid_window_mode_keys(keys)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid command-view mode keys"});
    }
    if (bytes.empty())
        return false;
    if (copy_mode && copy_mode->command_output) {
        auto &command_output = *copy_mode->command_output;
        const auto appended = command_output.append(bytes);
        if (!appended) {
            if (appended.error().code == TmuxErrorCode::invalid_argument)
                return std::unexpected(appended.error());
            // Parsing can fail after effects; retain its incomplete source rather than hiding it.
            auto refreshed =
                copy_mode->view.refresh_command_output(command_output.capture(), 0, true, keys);
            if (refreshed && *refreshed)
                touch_copy_display();
            return std::unexpected(appended.error());
        }
        auto refreshed = copy_mode->view.refresh_command_output(
            command_output.capture(), appended->discarded_rows, appended->reset_backing, keys);
        if (refreshed && *refreshed)
            touch_copy_display();
        return refreshed;
    }
    auto command_output = std::make_unique<PaneCommandOutput>(terminal.snapshot().size);
    const auto appended = command_output->append(bytes);
    if (!appended && appended.error().code == TmuxErrorCode::invalid_argument)
        return std::unexpected(appended.error());
    auto view = CopyMode::capture(command_output->capture(), keys);
    if (!view)
        return std::unexpected(view.error());
    copy_mode = PaneCopyMode{std::move(*view), std::move(command_output)};
    touch_copy_display();
    if (!appended)
        return std::unexpected(appended.error());
    return true;
}

bool Pane::cancel_copy_mode() noexcept {
    if (!copy_mode)
        return false;
    copy_mode.reset();
    touch_copy_display();
    return true;
}
} // namespace tmux_cxx
