#include "protocol/tmux/accepted_client_compatibility.hpp"

#include "client/client_view.hpp"
#include "commands/command_catalog.hpp"
#include "commands/command_display.hpp"
#include "commands/command_list.hpp"
#include "commands/command_text.hpp"
#include "key_table/default_key_binding_catalog.hpp"
#include "key_table/key_name.hpp"
#include "protocol/native/framing.hpp"
#include "terminal/terminal_key_decoder.hpp"
#include "window/window_size.hpp"
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>

#include <algorithm>
#include <string>

namespace tmux_cxx::protocol::tmux {
namespace {
/** @brief Append each shared immutable support fact once while preserving catalog order. */
void append_unique(StockConnectionCompatibility &report, std::string_view note) {
    if (!std::ranges::contains(report.limitations, note))
        report.limitations.emplace_back(note);
}

/** @brief Group complete catalog lines within a native note's byte bound without truncating
 * discovery. */
void append_catalog_line(StockConnectionCompatibility &report, std::string &note,
                         std::string_view line) {
    if (!note.empty() && note.size() + 1 + line.size() > native::compatibility_note_byte_limit) {
        append_unique(report, note);
        note.clear();
    }
    if (!note.empty())
        note.push_back('\n');
    note += line;
}

} // namespace

StockConnectionCompatibility
assess_accepted_client_compatibility(const TmuxProtocolProfile &profile, ConnectionMode mode,
                                     const commands::CommandCatalog &commands,
                                     const key_table::DefaultKeyBindingCatalog &keys,
                                     const StockConnectionCompatibility *previous) {
    auto report = TmuxCompatibilityPolicy{}.assess(
        profile, ProtocolDirection::stock_client_to_cxx_server, mode);
    report.commands = commands.spellings();
    append_unique(report, commands::command_list_support);
    append_unique(report, commands::command_text_support);
    std::string command_notes;
    for (const auto &description : commands.descriptions()) {
        append_catalog_line(report, command_notes,
                            "supported syntax: " + std::string(description.syntax));
        for (const auto note : description.notes)
            append_unique(report, note);
    }
    if (!command_notes.empty())
        append_unique(report, command_notes);
    if (mode == ConnectionMode::interactive) {
        append_unique(report, client_view_support);
        append_unique(report, window_size_support);
        append_unique(report, terminal_key_decoder_support);
        append_unique(report, key_table::key_table_support);
        std::string key_notes;
        keys.for_each_binding(
            /** @brief Group complete key descriptions within native note bounds and retain shared
             * owner facts once. */
            [&report, &key_notes](const key_table::KeyBindingDescription &description) {
                auto binding = "key " + std::string(description.table) + " " +
                               key_table::key_name(description.key) + ": " +
                               std::string(description.command);
                for (const auto argument : description.arguments)
                    binding += " " + commands::escape_argument(argument);
                append_catalog_line(report, key_notes, binding);
                for (const auto note : description.notes)
                    append_unique(report, note);
            });
        if (!key_notes.empty())
            append_unique(report, key_notes);
    }
    if (previous)
        retain_protocol_quirks(*previous, report);
    return report;
}
} // namespace tmux_cxx::protocol::tmux
