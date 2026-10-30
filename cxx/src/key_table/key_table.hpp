#pragma once

#include "key_table/key_binding.hpp"

#include <map>
#include <string>

namespace tmux_cxx {
class ServerKeyTables;
namespace key_table {
/** @brief Own one mutable table identity independently of its current server name mapping. */
class KeyTable {
  public:
    using Bindings = std::map<KeyCode, KeyBinding>; ///< Definitions ordered by normalized identity.
    /** @brief Create an empty table; default history belongs only to the initial seeded object. */
    explicit KeyTable(std::string name, bool default_history = false);
    /** @brief Borrow this object's name, including after its server mapping disappears. */
    std::string_view name() const noexcept;
    /** @brief Borrow current definitions until the next mutation of this table. */
    const Bindings &bindings() const noexcept;
    /** @brief Report whether this retained object currently binds the normalized key. */
    bool contains(KeyCode key) const noexcept;
    /** @brief Admit the matched immutable body, or return an empty optional for an unbound key. */
    Result<std::optional<KeyBindingEffect>> invoke(KeyCode key,
                                                   KeyBindingInvocation &invocation) const;

  private:
    friend class tmux_cxx::ServerKeyTables;
    std::string name_;     ///< Stable object name, never a lookup alias to a replacement table.
    Bindings bindings_;    ///< Complete bodies, replaced only after candidate validation.
    bool default_history_; ///< Preserve the initial named table after its last live key is removed.
};
} // namespace key_table
} // namespace tmux_cxx
