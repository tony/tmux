#pragma once

#include <tmux_cxx/commands/command_snapshot.hpp>

#include <optional>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Copy one normalized key and its complete retained command body.
 * @ingroup keys */
struct KeyBindingSnapshot {
    /** @brief Canonical spelling accepted by bind_key. */
    std::string key;
    /** @brief Optional user-supplied description. */
    std::optional<std::string> note;
    /** @brief Commands in execution order, without live targets. */
    std::vector<CommandSnapshot> commands;
};
/** @brief Copy one currently named table without retaining its mutable identity.
 * @ingroup keys */
struct KeyTableSnapshot {
    /** @brief Server-local table name. */
    std::string name;
    /** @brief Bindings ordered by normalized key identity. */
    std::vector<KeyBindingSnapshot> bindings;
};
/** @brief Copy the server's named tables; detached client-retained tables remain private.
 * @ingroup keys */
struct KeyTablesSnapshot {
    /** @brief Owning server's lifetime identity. */
    std::string server_instance;
    /** @brief Tables ordered by name. */
    std::vector<KeyTableSnapshot> tables;
};
} // namespace tmux_cxx
