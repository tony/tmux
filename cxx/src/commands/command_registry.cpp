#include "command_registry.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::commands {
Result<void> CommandRegistry::add_registration(CommandDescription description,
                                               CommandCatalog::CommandAdapter adapter) {
    if (registration_closed_ || description.name.empty() ||
        (description.operations.empty() && description.client_actions.empty())) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid or late command registration"});
    }
    if (description.syntax.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command syntax is empty"});
    }
    if (description.after_hook && (!valid_hook_name(description.after_hook->name) ||
                                   description.after_hook->scope != HookScope::session))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "command after-hook requires a valid session declaration"});
    for (const auto note : description.notes) {
        if (note.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "command support note is empty"});
    }
    if (description.continuation != ClientContinuation::unchanged &&
        description.continuation != ClientContinuation::attached) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "undeclared command continuation"});
    }
    if (description.output != CommandOutput::none && description.output != CommandOutput::printed) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "undeclared command output"});
    }
    if (description.default_command && !default_command_.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "duplicate default command"});
    }
    for (std::size_t index = 0; index < description.operations.size(); ++index) {
        const auto operation = description.operations[index];
        const auto earlier = description.operations.first(index);
        if (operation.value == 0 || std::ranges::find(earlier, operation) != earlier.end()) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "empty or duplicate required command operation"});
        }
    }
    for (std::size_t index = 0; index < description.client_actions.size(); ++index) {
        const auto action = description.client_actions[index];
        const auto earlier = description.client_actions.first(index);
        if (action.value.empty() || std::ranges::find(earlier, action) != earlier.end())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "empty or duplicate required client action"});
    }
    std::vector<std::string_view> registered_names{description.name};
    registered_names.insert(registered_names.end(), description.aliases.begin(),
                            description.aliases.end());
    std::ranges::sort(registered_names);
    if (registered_names.front().empty() ||
        std::ranges::adjacent_find(registered_names) != registered_names.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "duplicate or empty command spelling"});
    }
    for (auto name : registered_names) {
        for (const auto &registration : registrations_) {
            if (registration.description.name == name ||
                std::ranges::contains(registration.description.aliases, name)) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "duplicate command spelling"});
            }
        }
    }
    registrations_.push_back({description, adapter});
    if (description.default_command)
        default_command_ = description.name;
    return {};
}

Result<CommandCatalog> CommandRegistry::freeze(const protocol::native::OperationCatalog &operations,
                                               const ClientActionCatalog &client_actions) && {
    if (registrations_.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command catalog is empty"});
    }
    for (const auto &registration : registrations_) {
        for (const auto action : registration.description.client_actions) {
            if (!client_actions.contains(action))
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "command references an unavailable client action"});
        }
        for (const auto operation : registration.description.operations) {
            if (!operations.contains(operation)) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "command references an unavailable native operation"});
            }
        }
    }
    std::vector<CommandCatalog::Entry> commands;
    std::vector<CommandDescription> descriptions;
    descriptions.reserve(registrations_.size());
    for (const auto &registration : registrations_) {
        const auto &description = registration.description;
        descriptions.push_back(description);
        commands.push_back({description.name, description.name, registration.adapter});
        for (const auto alias : description.aliases)
            commands.push_back({alias, description.name, registration.adapter});
    }
    std::ranges::sort(commands, {}, &CommandCatalog::Entry::name);
    std::ranges::sort(descriptions, {}, &CommandDescription::name);
    registration_closed_ = true;
    return CommandCatalog(std::move(commands), std::move(descriptions), default_command_);
}
} // namespace tmux_cxx::commands
