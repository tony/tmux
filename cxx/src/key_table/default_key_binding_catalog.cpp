#include "key_table/default_key_binding_catalog.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::key_table {
DefaultKeyBindingCatalog::DefaultKeyBindingCatalog(std::vector<DefaultKeyBinding> bindings)
    : bindings_(std::move(bindings)) {}

std::span<const DefaultKeyBinding> DefaultKeyBindingCatalog::bindings() const noexcept {
    return bindings_;
}

bool DefaultKeyBindingCatalog::contains(std::string_view table, KeyCode key) const {
    return std::ranges::any_of(bindings_,
                               /** @brief Match a frozen declaration by table and normalized key. */
                               [&](const DefaultKeyBinding &binding) {
                                   return binding.description.table == table &&
                                          binding.description.key == key;
                               });
}
} // namespace tmux_cxx::key_table
