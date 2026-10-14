#include "window/format_fields.hpp"

namespace tmux_cxx::commands {
namespace {
/** @brief Restrict window getters to captured shared-window observations. */
using Field = FormatField<WindowFormatValues>;

/** @brief Static window declarations own immutable getter metadata. */
constexpr std::array window_fields{
    Field{"window_id", /** @brief Preserve shared window identity for tmux at-prefixed rendering. */
          [](const WindowFormatValues &values) { return values.window.id; }},
    Field{"window_name", /** @brief Borrow the shared name observed for this window. */
          [](const WindowFormatValues &values) { return std::string_view(values.window.name); }},
    Field{"window_width", /** @brief Return the shared outer width in terminal cells. */
          [](const WindowFormatValues &values) { return values.window.columns; }},
    Field{"window_height", /** @brief Return the shared outer height in terminal cells. */
          [](const WindowFormatValues &values) { return values.window.rows; }},
    Field{"window_panes", /** @brief Count logical panes, including panes hidden by zoom. */
          [](const WindowFormatValues &values) { return values.panes; }},
    Field{
        "window_layout", /** @brief Borrow the complete partition containing every retained pane. */
        [](const WindowFormatValues &values) { return std::string_view(values.layout.layout); }},
    Field{"window_visible_layout", /** @brief Borrow the displayed partition selected by current
                                      zoom state. */
          [](const WindowFormatValues &values) {
              return std::string_view(values.layout.visible_layout);
          }},
    Field{"window_zoomed_flag", /** @brief Report whether this shared window displays a fullscreen
                                   pane. */
          [](const WindowFormatValues &values) { return values.zoomed; }},
    Field{"window_linked", /** @brief Report whether multiple memberships retain this shared window.
                            */
          [](const WindowFormatValues &values) { return values.links > 1; }},
};
/** @brief Borrow validated window declarations for the process lifetime. */
constexpr FormatFieldCatalog<WindowFormatValues> window_catalog{window_fields};
} // namespace

const FormatFieldCatalog<WindowFormatValues> &window_format_fields() { return window_catalog; }
} // namespace tmux_cxx::commands
