#include "connection/native_server_channel.hpp"
#include <tmux_cxx/window/operations/read_window_layout.hpp>

#include <charconv>
#include <limits>
#include <stdexcept>

namespace tmux_cxx {
namespace {
constexpr std::uint64_t max_layout_axis = 512; ///< Match native window dimensions.
constexpr std::size_t max_layout_panes = 256;  ///< Match native pane and tree-depth bounds.

/** @brief Consume one required layout separator without allocating or retaining peer storage. */
bool consume_layout_separator(std::string_view &text, char separator) noexcept {
    if (text.empty() || text.front() != separator)
        return false;
    text.remove_prefix(1);
    return true;
}

/** @brief Consume one decimal layout value within its field's representation bound. */
bool read_layout_number(std::string_view &text, std::uint64_t &value,
                        std::uint64_t maximum) noexcept {
    if (text.empty())
        return false;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || value > maximum)
        return false;
    text.remove_prefix(static_cast<std::size_t>(parsed.ptr - text.data()));
    return true;
}

/** @brief Validate one bounded native partition cell and consume its complete textual shape. */
bool read_layout_cell(std::string_view &text, std::size_t depth, std::size_t &panes) noexcept {
    if (depth > max_layout_panes)
        return false;
    std::uint64_t width = 0, height = 0, left = 0, top = 0;
    if (!read_layout_number(text, width, max_layout_axis) || width == 0 ||
        !consume_layout_separator(text, 'x') ||
        !read_layout_number(text, height, max_layout_axis) || height == 0 ||
        !consume_layout_separator(text, ',') ||
        !read_layout_number(text, left, max_layout_axis - 1) ||
        !consume_layout_separator(text, ',') ||
        !read_layout_number(text, top, max_layout_axis - 1) || left + width > max_layout_axis ||
        top + height > max_layout_axis || text.empty())
        return false;
    if (text.front() == ',') {
        text.remove_prefix(1);
        std::uint64_t pane = 0;
        return read_layout_number(text, pane, std::numeric_limits<std::uint64_t>::max()) &&
               pane != 0 && ++panes <= max_layout_panes;
    }
    const char opening = text.front();
    if (opening != '{' && opening != '[')
        return false;
    text.remove_prefix(1);
    // Native partition containers always own at least two children.
    if (!read_layout_cell(text, depth + 1, panes) || !consume_layout_separator(text, ',') ||
        !read_layout_cell(text, depth + 1, panes))
        return false;
    while (!text.empty() && text.front() == ',') {
        text.remove_prefix(1);
        if (!read_layout_cell(text, depth + 1, panes))
            return false;
    }
    return consume_layout_separator(text, opening == '{' ? '}' : ']');
}

/** @brief Verify checksum, ASCII syntax, and bounded partition grammar before exposing peer text.
 */
bool valid_layout_dump(std::string_view layout) noexcept {
    if (layout.size() < 7 || layout[4] != ',')
        return false;
    unsigned expected = 0;
    const auto parsed = std::from_chars(layout.data(), layout.data() + 4, expected, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != layout.data() + 4)
        return false;
    unsigned checksum = 0;
    for (const unsigned char byte : layout.substr(5)) {
        if (!((byte >= '0' && byte <= '9') || byte == 'x' || byte == ',' || byte == '{' ||
              byte == '}' || byte == '[' || byte == ']'))
            return false;
        checksum = ((checksum >> 1) | ((checksum & 1) << 15)) + byte;
        checksum &= 0xffff;
    }
    auto body = layout.substr(5);
    std::size_t panes = 0;
    return checksum == expected && read_layout_cell(body, 1, panes) && body.empty();
}
} // namespace
Result<WindowLayoutSnapshot> ServerConnection::window_layout(WindowId window) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(window.value);
    auto reply = invoke_operation(ReadWindowLayout::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    try {
        protocol::native::NativePayloadReader reader(*reply);
        WindowLayoutSnapshot snapshot{reader.string(), WindowId{reader.u64()}, reader.string(),
                                      reader.string(), reader.u64()};
        reader.require_end();
        if (snapshot.server_instance != channel_->observed_server_instance() ||
            snapshot.window != window || window.value == 0 || snapshot.revision == 0 ||
            !valid_layout_dump(snapshot.layout) || !valid_layout_dump(snapshot.visible_layout)) {
            throw std::invalid_argument(
                "invalid window layout owner, identity, checksum, syntax, or revision");
        }
        return snapshot;
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(ReadWindowLayout::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
