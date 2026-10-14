#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

namespace tmux_cxx::commands {
/** @brief Borrow immutable fields for shared window geometry and retained partitions. */
const FormatFieldCatalog<WindowFormatValues> &window_format_fields();
} // namespace tmux_cxx::commands
