#include "protocol/tmux/accepted_client_compatibility.hpp"

#include "client/client_view.hpp"
#include "commands/command_catalog.hpp"
#include "commands/command_display.hpp"
#include "commands/command_list.hpp"
#include "commands/command_text.hpp"
#include "key_table/key_table_catalog.hpp"
#include "protocol/native/framing.hpp"
#include "terminal/terminal_key_decoder.hpp"
#include "window/window_size.hpp"
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>

#include <algorithm>
#include <array>
#include <charconv>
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

/** @brief Render every unsigned key component without locale or signed conversion. */
std::string hexadecimal(std::uint32_t value) {
    std::array<char, 8> digits{};
    const auto converted = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16);
    return {digits.data(), converted.ptr};
}

/** @brief Preserve unfamiliar keys and modifier bits without guessing their normalized meaning. */
std::string unknown_key(key_table::KeyCode key) {
    return "Key(0x" + hexadecimal(key.value) + ",modifiers=0x" +
           hexadecimal(static_cast<std::uint8_t>(key.modifiers)) + ")";
}

/** @brief Name normalized modifiers, ASCII controls, Unicode scalars, and declared special keys. */
std::string key_name(key_table::KeyCode key) {
    auto modifiers = static_cast<std::uint8_t>(key.modifiers);
    if ((modifiers & 0xf8U) != 0)
        return unknown_key(key);
    constexpr std::array named_keys{
        std::pair{key_table::escape_key.value, std::string_view{"Escape"}},
        std::pair{key_table::up_key.value, std::string_view{"Up"}},
        std::pair{key_table::down_key.value, std::string_view{"Down"}},
        std::pair{key_table::right_key.value, std::string_view{"Right"}},
        std::pair{key_table::left_key.value, std::string_view{"Left"}},
        std::pair{key_table::home_key.value, std::string_view{"Home"}},
        std::pair{key_table::end_key.value, std::string_view{"End"}},
        std::pair{key_table::page_up_key.value, std::string_view{"PageUp"}},
        std::pair{key_table::page_down_key.value, std::string_view{"PageDown"}},
        std::pair{std::uint32_t{9}, std::string_view{"Tab"}},
        std::pair{std::uint32_t{13}, std::string_view{"Enter"}},
        std::pair{std::uint32_t{32}, std::string_view{"Space"}},
        std::pair{std::uint32_t{127}, std::string_view{"BSpace"}}};
    std::string name;
    for (const auto &[value, spelling] : named_keys) {
        if (key.value == value) {
            name = spelling;
            break;
        }
    }
    if (name.empty()) {
        if (key.value < 32) {
            modifiers |= static_cast<std::uint8_t>(key_table::KeyModifier::control);
            if (key.value == 0)
                name = "Space";
            else if (key.value <= 26)
                name.push_back(static_cast<char>('a' + key.value - 1));
            else
                name.push_back(static_cast<char>('@' + key.value));
        } else if (key.value < 127) {
            name.push_back(static_cast<char>(key.value));
        } else if (key.value <= 0x10ffff && !(key.value >= 0xd800 && key.value <= 0xdfff)) {
            name = "U+" + hexadecimal(key.value);
        } else {
            return unknown_key(key);
        }
    }
    std::string prefix;
    if ((modifiers & static_cast<std::uint8_t>(key_table::KeyModifier::control)) != 0)
        prefix += "C-";
    if ((modifiers & static_cast<std::uint8_t>(key_table::KeyModifier::meta)) != 0)
        prefix += "M-";
    if ((modifiers & static_cast<std::uint8_t>(key_table::KeyModifier::shift)) != 0)
        prefix += "S-";
    return prefix + name;
}
} // namespace

StockConnectionCompatibility
assess_accepted_client_compatibility(const TmuxProtocolProfile &profile, ConnectionMode mode,
                                     const commands::CommandCatalog &commands,
                                     const key_table::KeyTableCatalog &keys,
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
                               key_name(description.key) + ": " + std::string(description.command);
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
