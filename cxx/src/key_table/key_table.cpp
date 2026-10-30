#include "key_table/key_table.hpp"
#include "client/client_command_queue.hpp"

#include <utility>

namespace tmux_cxx::key_table {
KeyTable::KeyTable(std::string name, bool default_history)
    : name_(std::move(name)), default_history_(default_history) {}
std::string_view KeyTable::name() const noexcept { return name_; }
const KeyTable::Bindings &KeyTable::bindings() const noexcept { return bindings_; }
bool KeyTable::contains(KeyCode key) const noexcept { return bindings_.contains(key); }

Result<std::optional<KeyBindingEffect>> KeyTable::invoke(KeyCode key,
                                                         KeyBindingInvocation &invocation) const {
    const auto entry = bindings_.find(key);
    if (entry == bindings_.end())
        return std::optional<KeyBindingEffect>{};
    // Admission retains definitions, never the mutable table or its binding node.
    const auto commands = entry->second.commands;
    auto effect = ClientCommandQueue::admit_key_commands(invocation, commands);
    if (!effect) {
        if (!commands.entries().empty())
            effect.error().operation = commands.entries().front().definition.name();
        return std::unexpected(effect.error());
    }
    return std::optional<KeyBindingEffect>{*effect};
}
} // namespace tmux_cxx::key_table
