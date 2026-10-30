#pragma once

#include "key_table/key_binding.hpp"
#include "pane/operations/copy_mode_command_catalog.hpp"

#include <tmux_cxx/window/mode_keys.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-[ to frozen copy-mode entry for the invoking client's selected pane. */
struct EnterCopyModeKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'['},
                                                                  "copy-mode"};
    ///< Default stock entry key and canonical command.
};

/** @brief Bind one copy-table key to its canonical send-keys action. */
template <WindowModeKeys Keys, key_table::KeyCode Key, class Command> struct CopyModeKeyBinding {
    static_assert(valid_window_mode_keys(Keys));
    static constexpr std::array<std::string_view, 2> arguments{"-X", Command::name};
    ///< Preserve the default count and resolve the selected pane when the command executes.
    static constexpr key_table::KeyBindingDescription description{
        Keys == WindowModeKeys::vi ? "copy-mode-vi" : "copy-mode", Key, "send-keys", arguments};
    ///< Persistent table identity and command arguments with static storage.
};

/** @brief Bind mode cancellation with mandatory re-resolution of following retained keys. */
template <WindowModeKeys Keys, key_table::KeyCode Key>
using CancelCopyModeKeyBinding = CopyModeKeyBinding<Keys, Key, CancelCopyModeCommand>;

/** @brief Adapt stock copy-pipe keys to automatic server-buffer copying and mode cancellation. */
template <WindowModeKeys Keys, key_table::KeyCode Key>
using CopySelectionAndCancelKeyBinding =
    CopyModeKeyBinding<Keys, Key, CopySelectionCommand<CopySelectionDisposition::cancel_mode>>;
} // namespace tmux_cxx
