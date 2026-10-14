#include "session/format_fields.hpp"

namespace tmux_cxx::commands {
namespace {
/** @brief Restrict each field getter to captured session values. */
using Field = FormatField<SessionFormatValues>;

/** @brief Static session declarations own immutable getter metadata. */
constexpr std::array session_fields{
    Field{"session_id", /** @brief Preserve the session identity for tmux dollar-prefixed rendering.
                         */
          [](const SessionFormatValues &values) { return values.session.id; }},
    Field{"session_name", /** @brief Borrow the observed session name without reparsing its
                             contents. */
          [](const SessionFormatValues &values) { return std::string_view(values.session.name); }},
    Field{
        "session_windows", /** @brief Count this session's memberships, including shared windows. */
        [](const SessionFormatValues &values) { return values.windows; }},
    Field{"session_attached", /** @brief Count clients currently attached to this session. */
          [](const SessionFormatValues &values) { return values.attached; }},
    Field{"session_many_attached", /** @brief Report whether more than one client is attached. */
          [](const SessionFormatValues &values) { return values.attached > 1; }},
    Field{"window_id", /** @brief Fall back to the session's selected shared-window identity. */
          [](const SessionFormatValues &values) { return values.session.window; }},
    Field{"pane_id", /** @brief Fall back to the selected pane of this session's current window. */
          [](const SessionFormatValues &values) { return values.session.pane; }},
};
/** @brief Borrow validated session declarations for the process lifetime. */
constexpr FormatFieldCatalog<SessionFormatValues> session_catalog{session_fields};
} // namespace

const FormatFieldCatalog<SessionFormatValues> &session_format_fields() { return session_catalog; }
} // namespace tmux_cxx::commands
