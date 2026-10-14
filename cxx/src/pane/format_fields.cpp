#include "pane/format_fields.hpp"

namespace tmux_cxx::commands {
namespace {
/** @brief Restrict pane getters to captured program geometry and terminal status. */
using Field = FormatField<PaneFormatValues>;

/** @brief Static pane declarations own immutable getter metadata. */
constexpr std::array pane_fields{
    Field{"pane_id", /** @brief Preserve pane identity for tmux percent-prefixed rendering. */
          [](const PaneFormatValues &values) { return values.pane.id; }},
    Field{"pane_index", /** @brief Return this pane's logical ordinal within its shared window. */
          [](const PaneFormatValues &values) { return values.index; }},
    Field{"pane_active", /** @brief Report selection by the pane's shared owning window. */
          [](const PaneFormatValues &values) { return values.pane.active; }},
    Field{"pane_width", /** @brief Return the program-terminal width excluding layout borders. */
          [](const PaneFormatValues &values) { return values.pane.columns; }},
    Field{"pane_height", /** @brief Return the program-terminal height excluding layout borders. */
          [](const PaneFormatValues &values) { return values.pane.rows; }},
    Field{
        "pane_left", /** @brief Return the pane's zero-based left cell within the shared window. */
        [](const PaneFormatValues &values) { return values.pane.left; }},
    Field{"pane_top", /** @brief Return the pane's zero-based top cell within the shared window. */
          [](const PaneFormatValues &values) { return values.pane.top; }},
    Field{
        "pane_right", /** @brief Return the inclusive rightmost cell of this pane's program
                         geometry. */
        [](const PaneFormatValues &values) { return values.pane.left + values.pane.columns - 1; }},
    Field{"pane_bottom", /** @brief Return the inclusive bottom cell of this pane's program
                            geometry. */
          [](const PaneFormatValues &values) { return values.pane.top + values.pane.rows - 1; }},
    Field{"pane_at_left", /** @brief Report whether pane geometry meets the window's left edge. */
          [](const PaneFormatValues &values) { return values.pane.left == 0; }},
    Field{"pane_at_right", /** @brief Compare the pane's exclusive right edge with the shared outer
                              width. */
          [](const PaneFormatValues &values) {
              return values.pane.left + values.pane.columns == values.window_columns;
          }},
    Field{"pane_at_top", /** @brief Report whether pane geometry meets the window's top edge. */
          [](const PaneFormatValues &values) { return values.pane.top == 0; }},
    Field{"pane_at_bottom", /** @brief Compare the pane's exclusive bottom edge with the shared
                               outer height. */
          [](const PaneFormatValues &values) {
              return values.pane.top + values.pane.rows == values.window_rows;
          }},
    Field{"pane_dead", /** @brief Preserve collected child-exit evidence after PTY closure. */
          [](const PaneFormatValues &values) { return values.status.dead; }},
    Field{"pane_floating_flag", /** @brief Report the current model's absence of floating-pane
                                   ownership. */
          [](const PaneFormatValues &) { return false; }},
    Field{"history_size", /** @brief Return retained primary scrollback row count. */
          [](const PaneFormatValues &values) { return values.status.history_size; }},
    Field{"history_limit", /** @brief Return the configured primary scrollback retention bound. */
          [](const PaneFormatValues &values) { return values.status.history_limit; }},
    Field{"history_bytes", /** @brief Preserve the measured native terminal-storage byte count
                              without narrowing. */
          [](const PaneFormatValues &values) { return values.status.history_bytes; }},
};
/** @brief Borrow validated pane declarations for the process lifetime. */
constexpr FormatFieldCatalog<PaneFormatValues> pane_catalog{pane_fields};
} // namespace

const FormatFieldCatalog<PaneFormatValues> &pane_format_fields() { return pane_catalog; }
} // namespace tmux_cxx::commands
