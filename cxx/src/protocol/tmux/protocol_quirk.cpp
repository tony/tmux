#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>

#include <algorithm>

namespace tmux_cxx::protocol::tmux {
bool activate_protocol_quirk(StockConnectionCompatibility &compatibility, ProtocolQuirk quirk) {
    const auto declaration = protocol_quirk(quirk);
    const auto mode = static_cast<unsigned>(compatibility.mode);
    if (compatibility.direction != declaration.direction || mode >= 8 ||
        (declaration.modes & (1U << mode)) == 0) {
        return false;
    }
    if (!std::ranges::contains(compatibility.quirks, declaration.name)) {
        compatibility.quirks.emplace_back(declaration.name);
        compatibility.limitations.emplace_back(declaration.consequence);
    }
    return true;
}

void retain_protocol_quirks(const StockConnectionCompatibility &previous,
                            StockConnectionCompatibility &replacement) {
    for (const auto quirk : {ProtocolQuirk::zero_terminal_dimensions_use_defaults,
                             ProtocolQuirk::unattached_control_channel_stays_open,
                             ProtocolQuirk::copy_keys_store_server_buffer,
                             ProtocolQuirk::layout_requests_validate_before_effects,
                             ProtocolQuirk::zoom_resize_commits_final_geometry,
                             ProtocolQuirk::pane_history_bytes_use_terminal_storage,
                             ProtocolQuirk::format_line_uses_enumeration_ordinal,
                             ProtocolQuirk::first_identified_client_starts_configuration,
                             ProtocolQuirk::hook_assignments_validate_before_effects,
                             ProtocolQuirk::hook_inspection_uses_modern_escaping,
                             ProtocolQuirk::pane_hook_formats_include_window,
                             ProtocolQuirk::key_inspection_uses_stdout,
                             ProtocolQuirk::pane_exit_keeps_surviving_zoom}) {
        const auto declaration = protocol_quirk(quirk);
        if (std::ranges::contains(previous.quirks, declaration.name)) {
            (void)activate_protocol_quirk(replacement, quirk);
        }
    }
}
} // namespace tmux_cxx::protocol::tmux
