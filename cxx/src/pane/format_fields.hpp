#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

namespace tmux_cxx::commands {
/** @brief Borrow immutable fields for pane geometry, selection, and retained terminal status. */
const FormatFieldCatalog<PaneFormatValues> &pane_format_fields();
} // namespace tmux_cxx::commands
