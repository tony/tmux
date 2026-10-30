#include "key_table/key_name.hpp"
#include "key_table/single_byte_key_parser.hpp"
#include "terminal/terminal_key_decoder.hpp"

#include <array>
#include <gtest/gtest.h>
#include <string>

namespace tmux_cxx::key_table {
namespace {
/** @brief Associate accepted spellings with independently specified normalized identities. */
struct NamedKey {
    std::string_view name;      ///< Accepted user spelling.
    KeyCode key;                ///< Expected normalized identity.
    std::string_view canonical; ///< Stable runtime snapshot spelling.
};

/** @brief Associate modifier spellings with independently encoded terminal input. */
struct TerminalKeyName {
    std::string_view name;      ///< Accepted user spelling.
    std::string_view bytes;     ///< Terminal input for the same key.
    std::string_view canonical; ///< Stable runtime snapshot spelling.
};
} // namespace

/** @brief Aliases and Unicode scalars preserve their identities through canonical snapshot names.
 */
TEST(KeyName, AliasesAndScalarsRoundTrip) {
    constexpr std::array keys{
        NamedKey{"up", up_key, "Up"},
        NamedKey{"Down", down_key, "Down"},
        NamedKey{"Left", left_key, "Left"},
        NamedKey{"Right", right_key, "Right"},
        NamedKey{"Home", home_key, "Home"},
        NamedKey{"End", end_key, "End"},
        NamedKey{"PageUp", page_up_key, "PPage"},
        NamedKey{"PgUp", page_up_key, "PPage"},
        NamedKey{"PageDown", page_down_key, "NPage"},
        NamedKey{"PgDn", page_down_key, "NPage"},
        NamedKey{"Delete", delete_key, "DC"},
        NamedKey{"Escape", escape_key, "Escape"},
        NamedKey{"Space", {' '}, "Space"},
        NamedKey{"Enter", {13}, "Enter"},
        NamedKey{"Tab", {9}, "Tab"},
        NamedKey{"BSpace", {127}, "BSpace"},
        NamedKey{"-", {'-'}, "-"},
        NamedKey{"A", {'A'}, "A"},
        NamedKey{"\xc2\x80", {0x80}, "\xc2\x80"},
        NamedKey{"\xc3\xa9", {0xe9}, "\xc3\xa9"},
        NamedKey{"\xe0\xa0\x80", {0x800}, "\xe0\xa0\x80"},
        NamedKey{"\xf0\x90\x80\x80", {0x10000}, "\xf0\x90\x80\x80"},
        NamedKey{"\xf4\x8f\xbf\xbf", {0x10ffff}, "\xf4\x8f\xbf\xbf"},
    };
    for (const auto &entry : keys) {
        SCOPED_TRACE(entry.name);
        const auto parsed = parse_key_name(entry.name);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(*parsed, entry.key);
        EXPECT_EQ(key_name(*parsed), entry.canonical);
        const auto reparsed = parse_key_name(entry.canonical);
        ASSERT_TRUE(reparsed);
        EXPECT_EQ(*reparsed, *parsed);
    }
}

/** @brief Modifier normalization matches terminal decoding rather than creating unreachable
 * character identities. */
TEST(KeyName, ModifiersMatchTerminalDecoder) {
    constexpr std::array keys{
        TerminalKeyName{"C-b", "\x02", "C-b"},
        TerminalKeyName{"m-c-B", "\x1b\x02", "C-M-b"},
        TerminalKeyName{"S-Up", "\x1b[1;2A", "S-Up"},
        TerminalKeyName{"M-Up", "\x1b[1;3A", "M-Up"},
        TerminalKeyName{"C-Up", "\x1b[1;5A", "C-Up"},
        TerminalKeyName{"s-m-c-Up", "\x1b[1;8A", "C-M-S-Up"},
        TerminalKeyName{"C-M-S-DC", "\x1b[3;8~", "C-M-S-DC"},
        TerminalKeyName{"M-x", "\x1bx", "M-x"},
        TerminalKeyName{"M-\xc3\xa9", "\x1b\xc3\xa9", "M-\xc3\xa9"},
        TerminalKeyName{"C-@", std::string_view{"\0", 1}, "C-Space"},
        TerminalKeyName{"M-C-Space", std::string_view{"\x1b\0", 2}, "C-M-Space"},
        TerminalKeyName{"C-?", "\x7f", "BSpace"},
        TerminalKeyName{"C-[", "\x1b", "Escape"},
        TerminalKeyName{"C-\\", "\x1c", "C-\\"},
        TerminalKeyName{"C-]", "\x1d", "C-]"},
        TerminalKeyName{"C-^", "\x1e", "C-^"},
        TerminalKeyName{"C-_", "\x1f", "C-_"},
        TerminalKeyName{"C-i", "\x09", "Tab"},
        TerminalKeyName{"C-m", "\x0d", "Enter"},
    };
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    for (const auto &entry : keys) {
        SCOPED_TRACE(entry.name);
        TerminalKeyDecoder decoder;
        auto decoded = decoder.peek(entry.bytes, start);
        if (decoded.status == TerminalKeyStatus::pending) {
            ASSERT_TRUE(decoder.next_deadline());
            decoded = decoder.peek(entry.bytes, *decoder.next_deadline());
        }
        ASSERT_TRUE(decoded.key);
        ASSERT_EQ(decoded.byte_count, entry.bytes.size());
        const auto parsed = parse_key_name(entry.name);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(*parsed, *decoded.key);
        EXPECT_EQ(key_name(*parsed), entry.canonical);
        const auto reparsed = parse_key_name(entry.canonical);
        ASSERT_TRUE(reparsed);
        EXPECT_EQ(*reparsed, *parsed);
    }
}

/** @brief Malformed text and unsupported keys cannot create bindings without matching terminal
 * input. */
TEST(KeyName, RejectsMalformedAndUnsupportedNames) {
    constexpr std::array<std::string_view, 31> names{
        "",
        "None",
        "Any",
        "MouseDown1Pane",
        "F1",
        "Insert",
        "BTab",
        "Unknown",
        "C-",
        "X-b",
        "ab",
        "C-1",
        "C-Tab",
        "C-Enter",
        "C-Escape",
        "C-\xc3\xa9",
        "S-a",
        "S-\xc3\xa9",
        "M-Escape",
        "M-[",
        "M-O",
        "M-C-[",
        "0x41",
        "U+0041",
        "^b",
        "\x02",
        "\xc0\xaf",
        "\xed\xa0\x80",
        "\xf4\x90\x80\x80",
        "\xe2\x82",
        "\xc3x",
    };
    for (const auto name : names) {
        SCOPED_TRACE(name);
        const auto parsed = parse_key_name(name);
        ASSERT_FALSE(parsed);
        EXPECT_EQ(parsed.error().code, TmuxErrorCode::invalid_argument);
    }
    EXPECT_FALSE(parse_key_name(std::string_view{"\0", 1}));
    EXPECT_FALSE(parse_key_name(std::string_view{"x\0", 2}));
}

/** @brief Invalid and unreachable identities remain diagnostics instead of becoming different valid
 * keys. */
TEST(KeyName, UnsupportedIdentitiesDoNotAliasValidKeys) {
    constexpr std::array keys{
        KeyCode{0xd800},
        KeyCode{0x110009},
        KeyCode{0xffffffff},
        KeyCode{'x', KeyModifier::shift_control},
        KeyCode{'b', KeyModifier::control},
        KeyCode{'a', KeyModifier::shift},
        KeyCode{0xe9, KeyModifier::shift_meta},
        KeyCode{escape_key.value, KeyModifier::meta},
        KeyCode{'[', KeyModifier::meta},
        KeyCode{'O', KeyModifier::meta},
    };
    for (const auto key : keys) {
        const auto name = key_name(key);
        EXPECT_FALSE(name.empty());
        EXPECT_FALSE(parse_key_name(name));
    }
}

/** @brief Runtime spelling support does not expand the existing session-prefix grammar. */
TEST(KeyName, SessionPrefixesRetainTheirSingleByteGrammar) {
    for (const auto name : {"Up", "M-b", "C-Space", "\xc3\xa9"}) {
        EXPECT_FALSE(parse_single_byte_key(name));
    }
    const auto control = parse_single_byte_key("C-b");
    ASSERT_TRUE(control);
    EXPECT_EQ(*control, KeyCode{2});
    const auto disabled = parse_single_byte_key("None");
    ASSERT_TRUE(disabled);
    EXPECT_FALSE(*disabled);
}
} // namespace tmux_cxx::key_table
