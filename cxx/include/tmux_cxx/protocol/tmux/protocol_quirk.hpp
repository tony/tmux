#pragma once

#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>

#include <cstdint>
#include <string_view>

namespace tmux_cxx::protocol::tmux {
/** @brief Identify a declared compatibility adjustment independently of its active report text.
 * @ingroup protocols */
enum class ProtocolQuirk : std::uint8_t {
    zero_terminal_dimensions_use_defaults,
    unattached_control_channel_stays_open,
    copy_keys_store_server_buffer,
    layout_requests_validate_before_effects,
    zoom_resize_commits_final_geometry,
    pane_history_bytes_use_terminal_storage,
    format_line_uses_enumeration_ordinal,
    first_identified_client_starts_configuration,
    hook_assignments_validate_before_effects,
    pane_exit_keeps_surviving_zoom,
    hook_inspection_uses_modern_escaping,
    pane_hook_formats_include_window,
    key_inspection_uses_stdout,
};

/** @brief Declare where one adjustment applies and the fidelity change users can observe.
 * @ingroup protocols */
struct ProtocolQuirkDescription {
    ProtocolQuirk id;            ///< Stable typed identity used by the adapter.
    std::string_view name;       ///< Stable public spelling exposed in compatibility reports.
    ProtocolDirection direction; ///< Adapter role permitted to activate this adjustment.
    std::uint8_t modes;         ///< Bit set of connection modes where this adjustment is permitted.
    std::string_view rationale; ///< Constraint that requires the adjustment.
    std::string_view consequence; ///< User-visible behavior changed by the adjustment.
    bool changes_fidelity; ///< True when strict compatibility may need to reject this adjustment.
};

/** @brief Return the declaration for a known compatibility adjustment. */
constexpr ProtocolQuirkDescription protocol_quirk(ProtocolQuirk quirk) {
    switch (quirk) {
    case ProtocolQuirk::key_inspection_uses_stdout:
        return {
            quirk,
            "key_inspection_uses_stdout",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "make complete key-table inspection deterministic across supported releases",
            "list-keys prints every result to stdout in table-name and normalized-key order with "
            "modern spacing and escaping; tmux 3.7 routes singleton results to status and its "
            "ordering differs; tmux 3.4 spacing and escaping differ",
            true};
    case ProtocolQuirk::zero_terminal_dimensions_use_defaults:
        return {
            quirk,
            "zero_terminal_dimensions_use_defaults",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive))),
            "the terminal engine requires nonzero bounded cell dimensions",
            "zero rows use 24 and zero columns use 80",
            true};
    case ProtocolQuirk::unattached_control_channel_stays_open:
        return {quirk,
                "unattached_control_channel_stays_open",
                ProtocolDirection::stock_client_to_cxx_server,
                static_cast<std::uint8_t>(1U << static_cast<unsigned>(ConnectionMode::control)),
                "keep an initially unattached control channel usable",
                "commands remain available after initially unattached startup; selected-session "
                "destruction exits attached clients",
                true};
    case ProtocolQuirk::copy_keys_store_server_buffer:
        return {quirk,
                "copy_keys_store_server_buffer",
                ProtocolDirection::stock_client_to_cxx_server,
                static_cast<std::uint8_t>(1U << static_cast<unsigned>(ConnectionMode::interactive)),
                "basic copy keys use the shared C++ paste-buffer operation",
                "registered copy-pipe key actions store an automatic server buffer and cancel copy "
                "mode; "
                "clipboard, copy-command, and external pipelines are not invoked",
                true};
    case ProtocolQuirk::layout_requests_validate_before_effects:
        return {
            quirk,
            "layout_requests_validate_before_effects",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "validate layout requests before preparing shared-window changes",
            "invalid or unsupported layout requests preserve zoom, geometry, and selection; "
            "stock tmux may unzoom before reporting an error",
            true};
    case ProtocolQuirk::zoom_resize_commits_final_geometry:
        return {
            quirk,
            "zoom_resize_commits_final_geometry",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "prepare terminal and copy state for the final shared-window geometry",
            "zoom transitions omit stock tmux's intermediate unzoom-resize-rezoom terminal "
            "reflows and resize signals",
            true};
    case ProtocolQuirk::pane_history_bytes_use_terminal_storage:
        return {
            quirk,
            "pane_history_bytes_use_terminal_storage",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "the C++ terminal owns libvterm storage and separate retained history cells",
            "history_bytes measures live libvterm allocation requests plus retained C++ history "
            "cell capacity, including parser and primary/alternate screens; allocator headers, "
            "deque storage, and allocator overhead are excluded; stock grid accounting differs",
            true};
    case ProtocolQuirk::format_line_uses_enumeration_ordinal:
        return {quirk,
                "format_line_uses_enumeration_ordinal",
                ProtocolDirection::stock_client_to_cxx_server,
                static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                          (1U << static_cast<unsigned>(ConnectionMode::control))),
                "listing ordinals follow the tested tmux 3.4 enumeration convention",
                "line is the zero-based prefilter ordinal, reset per session for list-windows and "
                "per window for list-panes; tmux 3.7 uses prefilter counts for those commands; "
                "line is absent from display-message",
                true};
    case ProtocolQuirk::first_identified_client_starts_configuration:
        return {
            quirk,
            "first_identified_client_starts_configuration",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "an older unidentified socket must not strand selected startup configuration",
            "the first fully identified client starts configuration ahead of older unidentified "
            "sockets; stock tmux requires its oldest accepted client",
            true};
    case ProtocolQuirk::hook_assignments_validate_before_effects:
        return {
            quirk,
            "hook_assignments_validate_before_effects",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "validate complete hook bodies and resource bounds before replacing assignments",
            "invalid whole replacements and first appends preserve the previous hook table; "
            "stock tmux may clear an override or create an empty one before reporting an error",
            true};
    case ProtocolQuirk::hook_inspection_uses_modern_escaping:
        return {
            quirk,
            "hook_inspection_uses_modern_escaping",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "share modern argument display rules with window naming",
            "show-hooks and hook_arguments use tmux 3.7 escaping; tmux 3.4 may print an additional "
            "backslash "
            "before a variable prefix without changing the executed argument",
            true};
    case ProtocolQuirk::pane_hook_formats_include_window:
        return {
            quirk,
            "pane_hook_formats_include_window",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "retain one event-time pane subject for all clients and native callers",
            "pane-mode-changed supplies hook_window and hook_window_name as in tmux 3.7; "
            "tmux 3.4 omits these fields",
            true};
    case ProtocolQuirk::pane_exit_keeps_surviving_zoom:
        return {
            quirk,
            "pane_exit_keeps_surviving_zoom",
            ProtocolDirection::stock_client_to_cxx_server,
            static_cast<std::uint8_t>((1U << static_cast<unsigned>(ConnectionMode::command)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::interactive)) |
                                      (1U << static_cast<unsigned>(ConnectionMode::control))),
            "retain the user's zoom target while another pane's program exits",
            "natural pane removal preserves a surviving zoom target and omits stock tmux's "
            "unzoom transition and its additional layout-change hook",
            true};
    }
    return {quirk,     "unknown", ProtocolDirection::stock_client_to_cxx_server, 0, "unknown",
            "unknown", true};
}

/** @brief Activate one policy-permitted adjustment and expose its observable consequence once. */
bool activate_protocol_quirk(StockConnectionCompatibility &compatibility, ProtocolQuirk quirk);

/** @brief Reapply typed active adjustments when a connection changes command or interactive mode.
 */
void retain_protocol_quirks(const StockConnectionCompatibility &previous,
                            StockConnectionCompatibility &replacement);
} // namespace tmux_cxx::protocol::tmux
