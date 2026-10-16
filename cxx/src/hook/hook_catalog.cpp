#include "hook/hook_catalog.hpp"

#include <algorithm>

namespace tmux_cxx {
namespace {
/** @brief Validate built-in names and their closed assignment scopes before catalog publication. */
bool valid_hook_description(const HookDescription &description) {
    const auto name = description.name;
    if (name.empty() || name.size() > hook_name_byte_limit || name.front() < 'a' ||
        name.front() > 'z')
        return false;
    const auto valid_name = std::ranges::all_of(
        name,
        /** @brief Accept canonical ASCII hook spelling without custom option or index syntax. */
        [](char byte) {
            return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-';
        });
    return valid_name &&
           (description.scope == HookScope::session || description.scope == HookScope::window ||
            description.scope == HookScope::pane);
}
} // namespace

Result<HookCatalog> HookCatalog::from_definitions(
    std::initializer_list<std::span<const HookDescription>> contributions) {
    HookCatalog catalog;
    for (const auto descriptions : contributions) {
        for (const auto &description : descriptions) {
            if (!valid_hook_description(description) || catalog.find(description.name))
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "invalid or duplicate hook declaration"});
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
