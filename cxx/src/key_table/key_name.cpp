#include "key_table/key_name.hpp"

#include "text/utf8.hpp"
#include "text/utf8_encode.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>

// Independent supported subset of key-string.c in tmux 3.4
// 9ae69c3795ab5ef6b4d760f6398cd9281151f632 and tmux 3.7
// 81f88f8517c9fc5371b56cf117530c6b477c96ac. Control characters retain the C0
// identities produced by TerminalKeyDecoder; extended character keys are unsupported.

namespace tmux_cxx::key_table {
namespace {
/** @brief Associate supported tmux aliases, placing each canonical spelling first. */
struct NamedKey {
    std::uint32_t value;   ///< Normalized decoder identity.
    std::string_view name; ///< Accepted case-insensitive tmux spelling.
};

constexpr std::array named_keys{
    NamedKey{escape_key.value, "Escape"},
    NamedKey{up_key.value, "Up"},
    NamedKey{down_key.value, "Down"},
    NamedKey{right_key.value, "Right"},
    NamedKey{left_key.value, "Left"},
    NamedKey{home_key.value, "Home"},
    NamedKey{end_key.value, "End"},
    NamedKey{page_up_key.value, "PPage"},
    NamedKey{page_down_key.value, "NPage"},
    NamedKey{delete_key.value, "DC"},
    NamedKey{9, "Tab"},
    NamedKey{13, "Enter"},
    NamedKey{32, "Space"},
    NamedKey{127, "BSpace"},
    NamedKey{page_up_key.value, "PageUp"},
    NamedKey{page_up_key.value, "PgUp"},
    NamedKey{page_down_key.value, "PageDown"},
    NamedKey{page_down_key.value, "PgDn"},
    NamedKey{delete_key.value, "Delete"},
}; ///< Source-supported aliases shared by parsing and canonical formatting.

/** @brief Fold ASCII names without locale-dependent Unicode transformations. */
char lower_ascii(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character + ('a' - 'A'))
                                                : character;
}

/** @brief Resolve a named key or one validated non-C0 UTF-8 scalar. */
std::optional<std::uint32_t> key_value(std::string_view name) {
    for (const auto &entry : named_keys) {
        if (std::ranges::equal(name, entry.name, {}, lower_ascii, lower_ascii))
            return entry.value;
    }
    if (name.empty() || name.size() > 4 || static_cast<unsigned char>(name.front()) < 32 ||
        !text::valid_utf8(name)) {
        return std::nullopt;
    }
    const auto lead = static_cast<unsigned char>(name.front());
    if (lead < 0x80)
        return name.size() == 1 ? std::optional<std::uint32_t>{lead} : std::nullopt;
    const std::size_t width = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    if (name.size() != width)
        return std::nullopt;
    std::uint32_t scalar = lead & (0x7fU >> width);
    for (std::size_t index = 1; index < width; ++index)
        scalar = (scalar << 6U) | (static_cast<unsigned char>(name[index]) & 0x3fU);
    return scalar;
}

/** @brief Accept only identities produced by the current terminal decoder. */
bool supported_key(KeyCode key) {
    const auto modifiers = static_cast<std::uint8_t>(key.modifiers);
    if ((modifiers & 0xf8U) != 0)
        return false;
    if (key.value >= up_key.value && key.value <= delete_key.value)
        return true;
    if (key.value > 0x10ffff || (key.value >= 0xd800 && key.value <= 0xdfff) ||
        (modifiers & 5U) != 0) {
        return false;
    }
    // Escape followed by Escape, '[' or 'O' is a sequence boundary, not a Meta scalar.
    return modifiers == 0 ||
           (key.value != escape_key.value && key.value != '[' && key.value != 'O');
}

/** @brief Keep rejected names explicit without retaining untrusted input in diagnostics. */
Result<KeyCode> invalid_key_name() {
    return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "unsupported key name"});
}

/** @brief Render every unsigned key component without locale or signed conversion. */
std::string hexadecimal(std::uint32_t value) {
    std::array<char, 8> digits{};
    const auto converted = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16);
    return {digits.data(), converted.ptr};
}
} // namespace

Result<KeyCode> parse_key_name(std::string_view name) {
    std::uint8_t modifiers = 0;
    while (name.size() >= 2 && name[1] == '-') {
        switch (lower_ascii(name[0])) {
        case 'c':
            modifiers |= static_cast<std::uint8_t>(KeyModifier::control);
            break;
        case 'm':
            modifiers |= static_cast<std::uint8_t>(KeyModifier::meta);
            break;
        case 's':
            modifiers |= static_cast<std::uint8_t>(KeyModifier::shift);
            break;
        default:
            return invalid_key_name();
        }
        name.remove_prefix(2);
    }
    auto value = key_value(name);
    if (!value)
        return invalid_key_name();
    if ((modifiers & static_cast<std::uint8_t>(KeyModifier::control)) != 0 && *value <= 0x10ffff) {
        if (*value >= 'a' && *value <= 'z')
            *value -= 'a' - 1;
        else if (*value >= '@' && *value <= '_')
            *value -= '@';
        else if (*value == ' ')
            *value = 0;
        else if (*value == '?')
            *value = 127;
        else
            return invalid_key_name();
        modifiers &= ~static_cast<std::uint8_t>(KeyModifier::control);
    }
    const KeyCode key{*value, static_cast<KeyModifier>(modifiers)};
    return supported_key(key) ? Result<KeyCode>{key} : invalid_key_name();
}

std::string key_name(KeyCode key) {
    if (!supported_key(key)) {
        return "Key(0x" + hexadecimal(key.value) + ",modifiers=0x" +
               hexadecimal(static_cast<std::uint8_t>(key.modifiers)) + ")";
    }
    auto modifiers = static_cast<std::uint8_t>(key.modifiers);
    std::string name;
    for (const auto &entry : named_keys) {
        if (key.value == entry.value) {
            name = entry.name;
            break;
        }
    }
    if (name.empty()) {
        if (key.value < 32) {
            modifiers |= static_cast<std::uint8_t>(KeyModifier::control);
            if (key.value == 0)
                name = "Space";
            else if (key.value <= 26)
                name.push_back(static_cast<char>('a' + key.value - 1));
            else
                name.push_back(static_cast<char>('@' + key.value));
        } else {
            text::append_utf8(name, static_cast<char32_t>(key.value));
        }
    }
    std::string prefix;
    if ((modifiers & static_cast<std::uint8_t>(KeyModifier::control)) != 0)
        prefix += "C-";
    if ((modifiers & static_cast<std::uint8_t>(KeyModifier::meta)) != 0)
        prefix += "M-";
    if ((modifiers & static_cast<std::uint8_t>(KeyModifier::shift)) != 0)
        prefix += "S-";
    return prefix + name;
}
} // namespace tmux_cxx::key_table
