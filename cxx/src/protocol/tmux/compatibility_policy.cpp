#include <tmux_cxx/pane/pane_output_cursor.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/session/session_event.hpp>

#include "commands/tmux_format.hpp"
#include "protocol/tmux/control/limits.hpp"

#include <string>

namespace tmux_cxx::protocol::tmux {
StockConnectionCompatibility TmuxCompatibilityPolicy::assess(const TmuxProtocolProfile &profile,
                                                             ProtocolDirection direction,
                                                             ConnectionMode mode) const {
    StockConnectionCompatibility report;
    report.profile = profile.name;
    report.direction = direction;
    report.mode = mode;
    report.limitations.push_back("wire evidence does not identify the remote tmux release");
    if (direction == ProtocolDirection::cxx_client_to_stock_server) {
        report.evidence.push_back("the caller selected an explicit stock-server profile");
        report.limitations.push_back("server support requires a #{version} response");
        return report;
    }
    (void)activate_protocol_quirk(report, ProtocolQuirk::layout_requests_validate_before_effects);
    (void)activate_protocol_quirk(report, ProtocolQuirk::zoom_resize_commits_final_geometry);
    (void)activate_protocol_quirk(report, ProtocolQuirk::pane_history_bytes_use_terminal_storage);
    (void)activate_protocol_quirk(report, ProtocolQuirk::format_line_uses_enumeration_ordinal);
    (void)activate_protocol_quirk(report, ProtocolQuirk::hook_assignments_validate_before_effects);
    (void)activate_protocol_quirk(report, ProtocolQuirk::pane_exit_keeps_surviving_zoom);
    (void)activate_protocol_quirk(report, ProtocolQuirk::hook_inspection_uses_modern_escaping);
    (void)activate_protocol_quirk(report, ProtocolQuirk::pane_hook_formats_include_window);
    report.evidence.push_back("descriptor-bearing identification selected the framing profile");
    report.verification = CompatibilityVerification::tested_subset;
    report.evidence.push_back(profile.layout == legacy_profile.layout
                                  ? "tmux 3.4 client fixture passed the declared subset"
                                  : "tmux 3.7 client fixture passed the declared subset");
    report.limitations.push_back(
        "tmux 3.7 default escaping of unsafe paste bytes is not implemented");
    report.limitations.push_back(
        "printed command output is bounded to " +
        std::to_string(commands::maximum_command_output_bytes / (1024U * 1024U)) + " MiB");
    report.limitations.push_back("window-rename notifications remain unsupported");
    report.limitations.push_back("window-selection notifications remain unsupported");
    report.limitations.push_back("mouse resizing and layout notifications are unsupported");
    report.limitations.push_back(
        "named layouts follow tmux 3.7 geometry; tmux 3.4 residual allocation to the final "
        "pane in even layouts and secondary main-layout strips is not reproduced; "
        "cycling uses all seven modern presets instead of the five-preset 3.4 order");
    report.limitations.push_back(
        "hooks support registered entity events, after-rename-session, after-select-window, "
        "literal command bodies, "
        "and asynchronous source-file acquisition; clientless wait-for waits and locks, other "
        "command after-hooks, "
        "explicit firing and asynchronous jobs remain unsupported");
    report.limitations.push_back(
        "show-hooks retains entered argument order instead of normalizing command flags");
    if (mode == ConnectionMode::command) {
        report.tier = SupportTier::general;
        report.support = CapabilitySupport::limited;
        report.limitations.push_back("only registered command spellings and syntax are available");
        report.limitations.push_back(
            "ordinary groups mixing printing and attachment are rejected before effects in "
            "either order; attachment with waiting or mutating commands is supported");
    } else if (mode == ConnectionMode::control) {
        report.tier = SupportTier::general;
        report.support = CapabilitySupport::limited;
        report.evidence.push_back(profile.layout == legacy_profile.layout
                                      ? "tmux 3.4 control client passed the declared subset"
                                      : "tmux 3.7 control client passed the declared subset");
        (void)activate_protocol_quirk(report, ProtocolQuirk::unattached_control_channel_stays_open);
        report.limitations.push_back("control lines accept registered command groups");
        report.limitations.push_back(
            "wait-for emits an early end guard on suspension; use a following command's "
            "observable result to prove queue completion");
        report.evidence.push_back(
            "attached control clients receive session selection, committed session catalog and "
            "rename notifications, and new linked-pane output");
        report.limitations.push_back("echo-disabled -CC control transport is unsupported");
        report.limitations.push_back(
            "no-output, pause-after, and wait-exit control flags are rejected before effects");
        report.limitations.push_back(
            "control lines use a " + std::to_string(control::maximum_line_bytes / 1024U) +
            " KiB bound and at most " + std::to_string(control::maximum_arguments) + " arguments");
        report.limitations.push_back(
            "each readiness turn admits at most " +
            std::to_string(control::maximum_commands_per_turn) +
            " commands and output backlog is bounded to " +
            std::to_string(control::maximum_output_bytes / (1024U * 1024U)) + " MiB");
        report.limitations.push_back("pane output retains " +
                                     std::to_string(pane_output_retention_bytes / 1024U) +
                                     " KiB per pane and queues at most " +
                                     std::to_string(control::pane_output_bytes_per_turn / 1024U) +
                                     " KiB of raw bytes per control-client update turn");
        report.limitations.push_back("pane output preserves per-pane byte order without "
                                     "reconstructing cross-pane chronology");
        report.limitations.push_back(
            "other control notifications, pause/continue, and subscriptions are unsupported");
        report.limitations.push_back("control metadata retains at most " +
                                     std::to_string(session_event_retention_records) +
                                     " committed session events");
        report.limitations.push_back(
            "a metadata observation gap closes the control client instead of resynchronizing it");
    } else {
        (void)activate_protocol_quirk(report, ProtocolQuirk::copy_keys_store_server_buffer);
        report.tier = SupportTier::general;
        report.support = CapabilitySupport::limited;
        report.limitations.push_back("tmux 3.4's 500-ms default escape-time is not reproduced");
    }
    return report;
}

StockConnectionCompatibility
TmuxCompatibilityPolicy::assess_stock_server(const TmuxProtocolProfile &profile,
                                             std::string_view release, ConnectionMode mode) const {
    StockConnectionCompatibility report;
    report.profile = profile.name;
    report.release = release;
    report.release_uncertain = false;
    report.direction = ProtocolDirection::cxx_client_to_stock_server;
    report.mode = mode;
    report.evidence.push_back("stock server returned #{version} over the selected profile");
    const bool verified_pair = (profile.layout == legacy_profile.layout && release == "3.4") ||
                               (profile.layout == modern_profile.layout && release == "3.7");
    if (!verified_pair) {
        report.limitations.push_back(
            "the server release and selected profile are not a tested pair");
        return report;
    }
    if (mode == ConnectionMode::control) {
        report.limitations.push_back("outbound stock control clients are unsupported");
        return report;
    }
    report.tier = SupportTier::general;
    report.support = CapabilitySupport::limited;
    report.verification = CompatibilityVerification::tested_subset;
    if (mode == ConnectionMode::interactive) {
        report.evidence.push_back("tmux " + std::string(release) +
                                  " server fixture passed interactive attachment");
        report.evidence.push_back(
            "real PTYs passed input, detach, reattach, resize, and terminal restoration after "
            "server loss");
        report.limitations.push_back(
            "attachment requires an explicit socket and target; autostart and discovery are "
            "unsupported");
        report.limitations.push_back(
            "standard terminfo capabilities only; extended feature inference is unsupported");
        report.limitations.push_back("local file streams are unsupported");
        report.limitations.push_back("detachkill parent SIGHUP is unsupported");
        report.limitations.push_back("server-requested shell execution is unsupported");
        return report;
    }
    report.evidence.push_back(release == "3.4" ? "tmux 3.4 server fixture passed command mode"
                                               : "tmux 3.7 server fixture passed command mode");
    report.limitations.push_back("only stdout and stderr command streams are captured");
    report.limitations.push_back(
        "session-name listing can fail if sessions change between its live queries");
    report.limitations.push_back(
        "interactive, control, read-file, and arbitrary file streams are unsupported");
    return report;
}
} // namespace tmux_cxx::protocol::tmux
