#include "hook/hook_catalog.hpp"
#include "hook/hook_limits.hpp"

#include <algorithm>

namespace tmux_cxx {
namespace {
/** @brief Validate built-in names and their closed assignment scopes before catalog publication. */
bool valid_hook_description(const HookDescription &description) {
    return valid_hook_name(description.name) &&
           (description.scope == HookScope::session || description.scope == HookScope::window ||
            description.scope == HookScope::pane);
}
} // namespace

Result<HookCatalog> HookCatalog::from_definitions(
    std::initializer_list<std::span<const HookDescription>> contributions) {
    HookCatalog catalog;
    for (const auto descriptions : contributions) {
        for (const auto &description : descriptions) {
            if (!valid_hook_description(description))
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "invalid hook declaration"});
            if (const auto *existing = catalog.find(description.name)) {
                if (existing->scope != description.scope)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::invalid_argument, "conflicting hook declaration"});
                continue;
            }
            if (catalog.descriptions_.size() == hook_catalog_name_limit)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "hook declaration limit exceeded"});
            catalog.descriptions_.push_back(description);
        }
    }
    return catalog;
}

const HookDescription *HookCatalog::find(std::string_view name) const noexcept {
    const auto entry = std::ranges::find(descriptions_, name, &HookDescription::name);
    return entry == descriptions_.end() ? nullptr : &*entry;
}
} // namespace tmux_cxx
