#include "key_table/key_binding_registry.hpp"
#include "commands/command_catalog.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::key_table {
Result<void> KeyBindingRegistry::add_registration(KeyBindingDescription description) {
    if (registration_closed_)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding registration is closed"});
    if (description.table.empty() || description.command.empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding description is incomplete"});
    for (const auto note : description.notes) {
        if (note.empty())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "key binding support note is empty",
                                             std::string(description.command)});
    }
    const auto duplicate = std::ranges::find_if(
        registrations_,
        /** @brief Match a declaration by its tmux table and normalized key. */
        [&](const KeyBindingDescription &candidate) {
            return candidate.table == description.table && candidate.key == description.key;
        });
    if (duplicate != registrations_.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "duplicate key-table binding"});
    registrations_.push_back(description);
    return {};
}

Result<KeyTableCatalog> KeyBindingRegistry::freeze(const commands::CommandCatalog &catalog) && {
    registration_closed_ = true;
    if (registrations_.empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding registry is empty"});
    std::ranges::sort(registrations_,
                      /** @brief Order declarations by tmux table and then normalized key. */
                      [](const KeyBindingDescription &left, const KeyBindingDescription &right) {
                          if (left.table != right.table)
                              return left.table < right.table;
                          return left.key < right.key;
                      });
    std::vector<KeyTable> tables;
    for (std::size_t first = 0; first < registrations_.size();) {
        const auto name = registrations_[first].table;
        std::vector<KeyTable::Binding> bindings;
        std::size_t next = first;
        while (next < registrations_.size() && registrations_[next].table == name) {
            const auto &description = registrations_[next];
            if (std::ranges::find(catalog.descriptions(), description.command,
                                  &commands::CommandDescription::name) ==
                catalog.descriptions().end())
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "key binding requires an available canonical command",
                              std::string(description.command)});
            std::vector<std::string> arguments{std::string(description.command)};
            arguments.insert(arguments.end(), description.arguments.begin(),
                             description.arguments.end());
            auto list = commands::CommandList::from_command(catalog, arguments);
            if (!list)
                return std::unexpected(list.error());
            bindings.push_back({description, std::move(*list)});
            ++next;
        }
        tables.push_back(KeyTable(name, std::move(bindings)));
        first = next;
    }
    return KeyTableCatalog(std::move(tables));
}
} // namespace tmux_cxx::key_table
