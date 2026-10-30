#pragma once

#include "commands/command_list.hpp"
#include "key_table/key_binding.hpp"

#include <concepts>
#include <functional>
#include <span>
#include <vector>

namespace tmux_cxx::key_table {
inline constexpr std::string_view key_table_support =
    "key tables retain complete command bodies; repeat, Any, mouse bindings, note-only updates, "
    "and quiet unbinding are unsupported";
///< Runtime subset shared by ordinary input and stock commands.

class KeyBindingRegistry;
/** @brief Retain one startup declaration and its prepared immutable commands. */
struct DefaultKeyBinding {
    KeyBindingDescription description; ///< Borrowed static declaration and support notes.
    commands::CommandList commands;    ///< Commands parsed once before the server starts.
};
/** @brief Describe startup defaults independently of mutable server key tables. */
class DefaultKeyBindingCatalog {
  public:
    /** @brief Borrow defaults in table/key order until catalog movement or destruction. */
    std::span<const DefaultKeyBinding> bindings() const noexcept;
    /** @brief Visit static declarations in table/key order. */
    template <class Visitor>
        requires std::invocable<Visitor &, const KeyBindingDescription &>
    void for_each_binding(Visitor &&visitor) const {
        for (const auto &binding : bindings_)
            std::invoke(visitor, binding.description);
    }
    /** @brief Report whether startup declared one normalized key in the named table. */
    bool contains(std::string_view table, KeyCode key) const;

  private:
    friend class KeyBindingRegistry;
    /** @brief Adopt validated defaults already sorted by table name and key. */
    explicit DefaultKeyBindingCatalog(std::vector<DefaultKeyBinding> bindings);
    std::vector<DefaultKeyBinding> bindings_; ///< Frozen startup declarations and prepared bodies.
};
} // namespace tmux_cxx::key_table
