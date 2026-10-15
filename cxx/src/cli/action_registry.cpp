#include "cli/action_registry.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::cli {
Result<void> ActionRegistry::add_registration(ActionDescription description,
                                              ActionCatalog::ActionAdapter adapter) {
    if (registration_closed_) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action registry is closed"});
    }
    if (description.name.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action spelling cannot be empty"});
    }
    if (adapter == nullptr) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action adapter cannot be null"});
    }
    if (description.default_action && !default_action_.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "duplicate default CLI action"});
    }
    std::vector<ActionCatalog::Entry> additions;
    additions.reserve(description.aliases.size() + 1);
    /** @brief Validate each candidate against both prior registrations and this atomic addition. */
    const auto append = [&](std::string_view spelling) -> Result<void> {
        if (spelling.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "CLI action spelling cannot be empty"});
        if (std::ranges::contains(registrations_, spelling, &ActionCatalog::Entry::name) ||
            std::ranges::contains(additions, spelling, &ActionCatalog::Entry::name))
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "duplicate CLI action spelling"});
        additions.push_back({spelling, description.name, description.operands, adapter});
        return {};
    };
    if (auto canonical = append(description.name); !canonical)
        return canonical;
    for (const auto alias : description.aliases) {
        if (auto added = append(alias); !added)
            return added;
    }
    registrations_.insert(registrations_.end(), additions.begin(), additions.end());
    if (description.default_action)
        default_action_ = description.name;
    return {};
}

Result<ActionCatalog> ActionRegistry::freeze() && {
    if (registration_closed_) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action registry is closed"});
    }
    if (registrations_.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action registry is empty"});
    }
    std::ranges::sort(registrations_, {}, &ActionCatalog::Entry::name);
    registration_closed_ = true;
    return ActionCatalog(std::move(registrations_), default_action_);
}
} // namespace tmux_cxx::cli
