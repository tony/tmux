#include <tmux_cxx/pane/pane_output_cursor.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/session/session_event.hpp>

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
    report.evidence.push_back("descriptor-bearing identification selected the framing profile");
    report.verification = CompatibilityVerification::tested_subset;
    report.evidence.push_back(profile.layout == legacy_profile.layout
                                  ? "tmux 3.4 client fixture passed the declared subset"
                                  : "tmux 3.7 client fixture passed the declared subset");
    report.limitations.push_back(
        "paste-buffer names require UTF-8, at most 128 bytes, and no control characters");
    report.limitations.push_back(
        "at most 50 explicitly named paste buffers of 256 KiB each are retained");
    report.limitations.push_back(
        "at most 50 automatic paste buffers of 256 KiB each are retained; automatic creation "
        "evicts only the oldest automatic buffer; stock list-buffers is unsupported");
    report.limitations.push_back(
        "paste preserves bytes except LF-to-CR separators; tmux 3.7 default escaping of unsafe "
        "bytes is not implemented");
    report.limitations.push_back(
        "list-windows/lsw accepts -a/-t/-F/-f; list-panes/lsp also accepts -s; "
        "display-message/display supports -p, optional -l, or -a, with -F or one message; "
        "repeated flags, nonprinting status messages, and other flags are unsupported");
    report.limitations.push_back(
        "read targets use the attached or sole session; ambiguous unattached or linked "
        "%pane/@window targets require session:index[.pane_index]; prefixes, patterns, "
        "relative targets, and activity-based default selection are unsupported");
    report.limitations.push_back(
        "missing display-message targets expand empty entity context; list targets fail; "
        "membership and pane base indices start at zero and are not configurable");
    report.limitations.push_back(
        "formats support captured entity fields, aliases, escapes, modern condition/value "
        "pairs with optional fallback, ==/!=/&&/||, and empty unknown fields; jobs, other "
        "modifiers, option/environment lookup, and subscriptions are unsupported");
    report.limitations.push_back(
        "formats are bounded to 64 KiB and 32 nested fields, with 1 MiB command output; "
        "list-sessions retains name-only default output and supports only an optional -F");
    report.limitations.push_back(
        "new-window supports [-d] [-t session[:index]] [-n literal-name] [--] [command]; omitted "
        "targets use queued context, client attachment, then session activity; omitted indices "
        "use the first free slot from zero and omitted names derive from the initial command; "
        "ongoing automatic renaming, formats, and other flags are unsupported");
    report.limitations.push_back(
        "select-window supports only exact -t session:index targets; window names, @identities, "
        "relative targets, and navigation flags are unsupported");
    report.limitations.push_back(
        "rename-window supports only -t session:index literal-name; formats, implicit targets, "
        "automatic naming, and window-rename notifications remain unsupported");
    report.limitations.push_back(
        "next-window and previous-window require explicit -t session targets; alerts, "
        "last-window, implicit targets, hooks, and selection notifications are unsupported");
    report.limitations.push_back(
        "has-session and kill-session require -t exact session names or $identities; implicit "
        "targets, -a/-C/-g flags, and extra operands are unsupported");
    report.limitations.push_back(
        "resize-pane requires exact -t %pane and an isolated -Z toggle, a direction with an "
        "optional count, or -x/-y dimensions in 1..2147483647; zero, percentages, mixed forms, "
        "duplicate flags, mouse resizing, implicit targets, and layout notifications are "
        "unsupported");
    report.limitations.push_back(
        "select-pane -Z preserves existing zoom while selecting an exact -t %pane; "
        "split-window -Z zooms its resulting pane; implicit targets and mixed zoom-resize forms "
        "are unsupported");
    report.limitations.push_back(
        "select-layout requires exact -t session:index and a named preset or -n/-p; "
        "next-layout and previous-layout require the same explicit target; main sizes use "
        "defaults; name prefixes, other options, custom layouts, hooks, and "
        "layout notifications are unsupported");
    report.limitations.push_back(
        "named layouts follow tmux 3.7 geometry; tmux 3.4 residual allocation to the final "
        "pane in even layouts and secondary main-layout strips is not reproduced; "
        "cycling uses all seven modern presets instead of the five-preset 3.4 order");
    report.limitations.push_back(
        "window names require nonempty UTF-8, at most 128 bytes, and no ASCII controls or DEL; "
        "hooks and window-selection notifications remain unsupported");
    report.limitations.push_back(
        "paste-buffer requires -t %pane and accepts an optional -b name; default paste selects "
        "the newest automatic buffer; delete-after, custom separators, raw "
        "paste, and bracketed paste are unsupported");
    report.limitations.push_back(
        "set-option supports -g or exact -t assignments for session prefix/prefix2 and window "
        "mode-keys; -w forces window scope; unset and implicit targets are unsupported");
    report.limitations.push_back(
        "set-window-option/setw supports mode-keys emacs/vi through global defaults or exact "
        "session:index targets; grouped flags are accepted when -t ends the group; stock "
        "show-options and other window options remain unsupported");
    report.limitations.push_back(
        "copy-mode requires exact -t %pane; send-keys -X requires an explicit pane and a "
        "registered action; -N is positive and affects only relative movement and scrolling");
    report.limitations.push_back(
        "basic copy mode freezes captured cells while program parsing and raw output continue; "
        "reentry preserves the capture; cancel restores the live program display");
    report.limitations.push_back(
        "copy selections use live window mode-keys for endpoint inclusion and cached entry "
        "keys for reverse highlighting; extraction preserves whole UTF-8 cells and is "
        "bounded to 256 KiB");
    report.limitations.push_back(
        "copy reflow preserves written-space extent and soft wraps; historical erased-cell "
        "high-water marks and original tab provenance are unavailable");
    report.limitations.push_back(
        "copy search, word and rectangular selection, mouse, clipboard, copy-pipe commands, "
        "custom mode-style, and configurable key tables remain unsupported");
    report.limitations.push_back(
        "prefix and prefix2 accept None, one ASCII byte, or C-a through C-z; broader tmux key "
        "syntax is unsupported");
    report.limitations.push_back(
        "command groups prepare registered syntax before effects; targets resolve when commands "
        "fire; runtime errors skip the failing group's remaining commands without rollback");
    report.limitations.push_back(
        "wait-for supports named signals and global locks; pending waits suspend only their "
        "client queue; channel names use 1..128 bytes without NUL");
    report.limitations.push_back(
        "configuration expansion, hooks, and asynchronous jobs are unsupported; source-file "
        "supports literal paths and selected startup configuration");
    if (mode == ConnectionMode::command) {
        report.tier = SupportTier::general;
        report.support = CapabilitySupport::limited;
        report.limitations.push_back("only registered command spellings and syntax are available");
        report.limitations.push_back("session names require UTF-8 and at most 128 bytes");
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
        report.limitations.push_back(
            "control lines support registered command groups, quotes, escapes, and token-leading "
            "comments; configuration expansion is unsupported");
        report.limitations.push_back(
            "wait-for emits an early end guard on suspension; use a following command's "
            "observable result to prove queue completion");
        report.evidence.push_back(
            "attached control clients receive session selection, committed session catalog and "
            "rename notifications, and new linked-pane output");
        report.limitations.push_back(
            "attach-session accepts an optional -t exact target and supports attachment and "
            "switching; omitted targets use execution-time session selection");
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
        report.limitations.push_back("ordinary-client borders use basic ASCII without "
                                     "capability-sensitive glyphs or styles");
        report.limitations.push_back(
            "the prefix table contains C-b send-prefix, quote and percent split, d detach, "
            "c new-window, o next-pane, [ copy mode, ] default paste, z zoom, n/p window "
            "navigation, "
            "Space layout cycling, and digit window indices; missing indices preserve selection "
            "and "
            "attachment and report a bounded client error; configurable tables remain unsupported");
        report.limitations.push_back(
            "the latest attached client controls shared window dimensions");
        report.limitations.push_back(
            "terminal key decoding uses a fixed 10 ms first-fragment deadline; tmux 3.4's "
            "500 ms default escape-time, terminfo-specific keys, and extended keys are "
            "unsupported");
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
