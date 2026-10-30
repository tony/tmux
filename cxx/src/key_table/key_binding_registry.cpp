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

Result<DefaultKeyBindingCatalog>
KeyBindingRegistry::freeze(const commands::CommandCatalog &catalog) && {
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
    std::vector<DefaultKeyBinding> bindings;
    for (const auto &description : registrations_) {
        if (std::ranges::find(catalog.descriptions(), description.command,
                              &commands::CommandDescription::name) == catalog.descriptions().end())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "key binding requires an available canonical command",
                                             std::string(description.command)});
        std::vector<std::string> arguments{std::string(description.command)};
        arguments.insert(arguments.end(), description.arguments.begin(),
                         description.arguments.end());
        auto list = commands::CommandList::from_command(catalog, arguments);
        if (!list)
            return std::unexpected(list.error());
        bindings.push_back({description, std::move(*list)});
    }
    return DefaultKeyBindingCatalog(std::move(bindings));
}
} // namespace tmux_cxx::key_table
