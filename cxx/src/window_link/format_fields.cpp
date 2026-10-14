#include "window_link/format_fields.hpp"

namespace tmux_cxx::commands {
namespace {
/** @brief Restrict membership getters to session selection and shared zoom observations. */
using Field = FormatField<WindowLinkFormatValues>;

/** @brief Render current or previous membership flags followed by shared zoom state. */
std::string selection_flags(const WindowLinkFormatValues &values) {
    std::string flags;
    if (values.link.id == values.current) {
        flags += '*';
    } else if (values.previous && values.link.id == *values.previous) {
        flags += '-';
    }
    if (values.zoomed) {
        flags += 'Z';
    }
    return flags;
}

/** @brief Static window link declarations own immutable getter metadata. */
constexpr std::array window_link_fields{
    Field{"window_index", /** @brief Preserve the window index owned by this session membership. */
          [](const WindowLinkFormatValues &values) { return values.link.index; }},
    Field{
        "window_active", /** @brief Compare this membership with its session's current selection. */
        [](const WindowLinkFormatValues &values) { return values.link.id == values.current; }},
    Field{"window_last", /** @brief Compare this membership with its session's previous surviving
                            selection. */
          [](const WindowLinkFormatValues &values) {
              return values.previous && values.link.id == *values.previous;
          }},
    Field{"window_flags", /** @brief Render supported selection and zoom markers in tmux flag order.
                           */
          [](const WindowLinkFormatValues &values) { return selection_flags(values); }},
    Field{"window_raw_flags", /** @brief Return literal selection and zoom markers without style
                                 expansion. */
          [](const WindowLinkFormatValues &values) { return selection_flags(values); }},
};
/** @brief Borrow validated window link declarations for the process lifetime. */
constexpr FormatFieldCatalog<WindowLinkFormatValues> window_link_catalog{window_link_fields};
} // namespace

const FormatFieldCatalog<WindowLinkFormatValues> &window_link_format_fields() {
    return window_link_catalog;
}
} // namespace tmux_cxx::commands
