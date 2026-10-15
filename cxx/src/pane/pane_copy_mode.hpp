#pragma once

#include "pane/command_output.hpp"
#include "pane/copy_mode.hpp"

#include <memory>

namespace tmux_cxx {
/** @brief Keep a pane's navigation and optional command parser under one cancellation lifetime. */
struct PaneCopyMode {
    CopyMode view; ///< Owned displayed rows, cursor, viewport, and selection.
    std::unique_ptr<PaneCommandOutput> command_output; ///< Present only for printed command rows.
};
} // namespace tmux_cxx
