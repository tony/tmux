#include "key_table/key_binding_registry.hpp"
#include "commands/command_catalog.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::key_table {
Result<void> KeyBindingRegistry::add_registration(KeyBindingDescription description,
                                                  KeyTable::KeyBindingAdapter adapter) {
    if (registration_closed_) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding registration is closed"});
    }
    if (description.table.empty() || description.command.empty() || !adapter) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding description is incomplete"});
    }
    if (description.operations.empty() && description.commands.empty()) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "key binding requires an operation or command",
                                         std::string(description.command)});
    }
    for (const auto note : description.notes) {
        if (note.empty())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "key binding support note is empty",
                                             std::string(description.command)});
    }
    for (std::size_t index = 0; index < description.operations.size(); ++index) {
        const auto operation = description.operations[index];
        if (operation.value == 0) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "key binding requires a nonzero operation identity",
                                             std::string(description.command)});
        }
        const auto preceding = description.operations.first(index);
        if (std::ranges::find(preceding, operation) != preceding.end()) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "key binding repeats an operation prerequisite",
                                             std::string(description.command)});
        }
    }
    for (std::size_t index = 0; index < description.commands.size(); ++index) {
        const auto name = description.commands[index];
        const auto preceding = description.commands.first(index);
        if (name.empty() || std::ranges::find(preceding, name) != preceding.end())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "empty or duplicate command prerequisite",
                                             std::string(description.command)});
    }
    const auto duplicate = std::ranges::find_if(
        registrations_,
        /** @brief Match one existing registration by its tmux table and normalized key. */
        [&](const Registration &candidate) {
            return candidate.description.table == description.table &&
                   candidate.description.key == description.key;
        });
    if (duplicate != registrations_.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "duplicate key-table binding"});
    }
    registrations_.push_back({description, adapter});
    return {};
}

Result<KeyTableCatalog>
KeyBindingRegistry::freeze(const protocol::native::OperationCatalog &operations,
                           const commands::CommandCatalog *command_catalog) && {
    registration_closed_ = true;
    if (registrations_.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key binding registry is empty"});
    }
    for (const auto &registration : registrations_) {
        for (const auto name : registration.description.commands) {
            if (!command_catalog || std::ranges::find(command_catalog->descriptions(), name,
                                                      &commands::CommandDescription::name) ==
                                        command_catalog->descriptions().end())
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "key binding requires an unavailable canonical command",
                              std::string(registration.description.command)});
        }
        for (const auto operation : registration.description.operations) {
            if (!operations.contains(operation)) {
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "key binding requires an unregistered operation",
                                                 std::string(registration.description.command)});
            }
        }
    }
    std::ranges::sort(registrations_,
                      /** @brief Order bindings by tmux table and then normalized key. */
                      [](const Registration &left, const Registration &right) {
                          if (left.description.table != right.description.table) {
                              return left.description.table < right.description.table;
                          }
                          return left.description.key < right.description.key;
                      });
    std::vector<KeyTable> tables;
    for (std::size_t first = 0; first < registrations_.size();) {
        const auto name = registrations_[first].description.table;
        std::vector<KeyTable::Binding> bindings;
        std::size_t next = first;
        while (next < registrations_.size() && registrations_[next].description.table == name) {
            bindings.push_back({registrations_[next].description, registrations_[next].adapter});
            ++next;
        }
        tables.push_back(KeyTable(name, std::move(bindings)));
        first = next;
    }
    return KeyTableCatalog(std::move(tables));
}
} // namespace tmux_cxx::key_table
