#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

namespace tmux_cxx::commands {
/** @brief Borrow immutable session fields and selected-entity fallback identities. */
const FormatFieldCatalog<SessionFormatValues> &session_format_fields();
} // namespace tmux_cxx::commands
