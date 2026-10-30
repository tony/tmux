#pragma once

#include "key_table/default_key_binding_catalog.hpp"

#include <concepts>

namespace tmux_cxx::commands {
class CommandCatalog;
}

namespace tmux_cxx::key_table {
/** @brief Require an immutable entity-owned default command declaration. */
template <class Binding>
concept RegisteredKeyBinding = requires {
    { Binding::description } -> std::convertible_to<KeyBindingDescription>;
};

/** @brief Validate typed key bindings before constructing immutable named tables. */
class KeyBindingRegistry {
  public:
    /** @brief Register one typed binding whose immutable description outlives the catalog. */
    template <RegisteredKeyBinding Binding> Result<void> add() {
        return add_registration(Binding::description);
    }
    /** @brief Parse canonical commands once before publishing immutable default tables. */
    Result<DefaultKeyBindingCatalog> freeze(const commands::CommandCatalog &commands) &&;

  private:
    /** @brief Reject empty, duplicate, or late binding descriptions before storing them. */
    Result<void> add_registration(KeyBindingDescription description);
    std::vector<KeyBindingDescription> registrations_; ///< Mutable startup declarations.
    bool registration_closed_ = false; ///< Prevent reuse after catalog construction.
};
} // namespace tmux_cxx::key_table
