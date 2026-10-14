#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

namespace tmux_cxx::commands {
/** @brief Borrow immutable fields for session-local window membership and selection. */
const FormatFieldCatalog<WindowLinkFormatValues> &window_link_format_fields();
} // namespace tmux_cxx::commands
