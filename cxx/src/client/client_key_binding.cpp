#include "client/client_key_input.hpp"
#include "key_table/server_key_tables.hpp"

// Selection ordering follows tmux 3.4 and 3.7 server_client_key_callback;
// defaults are classified by name, while ownership and removal use object identity.
namespace tmux_cxx {
Result<std::optional<key_table::KeyBindingEffect>>
ClientKeyInput::route_binding(ServerKeyTables &tables, const SessionPrefixKeys &prefix_keys,
                              std::optional<key_table::KeyCode> key, std::string_view pane_table,
                              key_table::KeyBindingInvocation &invocation) {
    /** @brief Reject bounded table allocation without waiting on this key's own command queue. */
    const auto routing_table = [&](std::string_view name) {
        auto table = tables.get_or_create(name);
        if (!table)
            invocation.retry_key_on_backpressure = false;
        return table;
    };
    if (!selected_table_) {
        auto root = routing_table(root_table);
        if (!root)
            return std::unexpected(root.error());
        selected_table_ = std::move(*root);
    }
    const auto original = selected_table_;
    auto lookup = selected_table_;
    if (lookup->name() == root_table && pane_table != root_table) {
        auto mode = routing_table(pane_table);
        if (!mode)
            return std::unexpected(mode.error());
        lookup = std::move(*mode);
    }
    bool fallback = false;
    for (;;) {
        if (lookup->name() != prefix_table && key && prefix_keys.contains(*key)) {
            auto prefix = routing_table(prefix_table);
            if (!prefix)
                return std::unexpected(prefix.error());
            selected_table_ = std::move(*prefix);
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        if (key && lookup->contains(*key)) {
            auto root = routing_table(root_table);
            if (!root)
                return std::unexpected(root.error());
            // Reset before dispatch so switch-client -T inside the body keeps its selection.
            selected_table_ = std::move(*root);
            auto admitted = lookup->invoke(*key, invocation);
            if (!admitted && admitted.error().code == TmuxErrorCode::backpressure &&
                invocation.retry_key_on_backpressure)
                selected_table_ = original;
            return admitted;
        }
        if (lookup->name() == root_table) {
            if (fallback) {
                selected_table_ = std::move(lookup);
                return key_table::KeyBindingEffect::client_selection_unchanged;
            }
            return std::optional<key_table::KeyBindingEffect>{};
        }
        auto root = routing_table(root_table);
        if (!root)
            return std::unexpected(root.error());
        lookup = std::move(*root);
        fallback = true;
    }
}
} // namespace tmux_cxx
