#include "client/client_status_line.hpp"

#include "commands/command.hpp"
#include "terminal/scalar_width.hpp"
#include "text/utf8.hpp"

#include <algorithm>

namespace tmux_cxx {
namespace {
/** @brief Borrow one complete display glyph, including combining scalars attached to its base. */
struct LiteralGlyph {
    std::string_view text; ///< Borrowed complete scalar encodings within validated text.
    char32_t first;        ///< Base or escaped control scalar.
    std::size_t columns;   ///< Display columns, including visible control notation.
    bool blank_base;       ///< A leading combining sequence needs its own blank cell.
};

/** @brief Consume one scalar from valid UTF-8 at a scalar-boundary byte offset. */
char32_t read_literal_scalar(std::string_view text, std::size_t &offset) {
    const auto first = static_cast<unsigned char>(text[offset++]);
    if (first < 0x80) {
        return first;
    }
    unsigned remaining = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    char32_t scalar = first & (remaining == 1 ? 0x1fU : remaining == 2 ? 0x0fU : 0x07U);
    while (remaining-- != 0) {
        scalar = (scalar << 6U) | (static_cast<unsigned char>(text[offset++]) & 0x3fU);
    }
    return scalar;
}

/** @brief Recognize terminal controls that must never pass through as literal status bytes. */
bool is_literal_control(char32_t scalar) {
    return scalar < 0x20 || (scalar >= 0x7f && scalar <= 0x9f);
}

/** @brief Group a base and its combining scalars without allocating an intermediate glyph table.
 * @details Input must be valid UTF-8 and the offset must precede a scalar.
 */
LiteralGlyph read_literal_glyph(std::string_view text, std::size_t &offset) {
    const auto begin = offset;
    const auto first = read_literal_scalar(text, offset);
    if (is_literal_control(first)) {
        return {text.substr(begin, offset - begin), first, first <= 0x7f ? 2U : 4U, false};
    }
    const auto width = terminal::scalar_width(first).value();
    while (offset < text.size()) {
        auto next = offset;
        const auto scalar = read_literal_scalar(text, next);
        if (is_literal_control(scalar) || terminal::scalar_width(scalar).value() != 0) {
            break;
        }
        offset = next;
    }
    return {text.substr(begin, offset - begin), first, static_cast<std::size_t>(std::max(width, 1)),
            width == 0};
}

/** @brief Emit visible control notation or a whole glyph with its required combining base. */
void append_literal_glyph(std::string &output, const LiteralGlyph &glyph) {
    if (glyph.first < 0x20 || glyph.first == 0x7f) {
        output.push_back('^');
        output.push_back(static_cast<char>(glyph.first ^ 0x40));
    } else if (glyph.first >= 0x80 && glyph.first <= 0x9f) {
        constexpr std::string_view hex = "0123456789ABCDEF";
        output.push_back('<');
        output.push_back(hex[glyph.first >> 4U]);
        output.push_back(hex[glyph.first & 0x0fU]);
        output.push_back('>');
    } else {
        if (glyph.blank_base) {
            output.push_back(' ');
        }
        output.append(glyph.text);
    }
}

/** @brief Append a whole-glyph prefix of valid literal text and return its occupied columns. */
std::size_t append_literal_prefix(std::string &output, std::string_view text, std::size_t columns) {
    std::size_t occupied = 0;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const auto glyph = read_literal_glyph(text, offset);
        if (glyph.columns > columns - occupied) {
            break;
        }
        append_literal_glyph(output, glyph);
        occupied += glyph.columns;
    }
    return occupied;
}
} // namespace

Result<ClientStatusLine> compose_client_status_line(const ClientStatusSnapshot &status,
                                                    std::uint16_t columns) {
    if (columns == 0) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client status requires visible columns"});
    }
    ClientStatusLine line;
    if (const auto *message = std::get_if<ClientMessage>(&status.content)) {
        if (message->text.size() > client_message_byte_limit || !text::valid_utf8(message->text)) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid literal client message"});
        }
        append_literal_prefix(line.text, message->text, columns);
        return line;
    }
    const auto *prompt = std::get_if<ClientPromptSnapshot>(&status.content);
    if (prompt == nullptr) {
        return line;
    }
    if (prompt->text.size() > commands::command_group_byte_limit ||
        !text::valid_utf8(prompt->label) || !text::valid_utf8(prompt->text) ||
        prompt->cursor > prompt->text.size() ||
        (prompt->cursor < prompt->text.size() &&
         (static_cast<unsigned char>(prompt->text[prompt->cursor]) & 0xc0U) == 0x80U)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid literal client prompt"});
    }
    const auto prefix_columns = append_literal_prefix(line.text, prompt->label, columns - 1U);
    const auto available = columns - prefix_columns;
    std::size_t cursor_columns = 0;
    std::size_t offset = 0;
    while (offset < prompt->cursor) {
        cursor_columns += read_literal_glyph(prompt->text, offset).columns;
    }
    const auto minimum_scroll = cursor_columns < available ? 0 : cursor_columns - available + 1;
    std::size_t scrolled = 0;
    offset = 0;
    while (scrolled < minimum_scroll) {
        scrolled += read_literal_glyph(prompt->text, offset).columns;
    }
    append_literal_prefix(line.text, std::string_view(prompt->text).substr(offset), available);
    line.cursor = static_cast<std::uint16_t>(prefix_columns + cursor_columns - scrolled);
    return line;
}
} // namespace tmux_cxx
