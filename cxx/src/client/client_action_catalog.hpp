#pragma once

#include "client/client_action.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <algorithm>
#include <array>
#include <concepts>
#include <span>
#include <utility>

namespace tmux_cxx {
class Server;

/** @brief Require a typed request, result, and immutable description for a linked client action. */
template <class Action>
concept DeclaredClientAction = requires(Server &server, typename Action::Request request) {
    { Action::description } -> std::convertible_to<ClientActionDescription>;
    {
        Action::execute(server, std::move(request))
    } -> std::same_as<Result<typename Action::Response>>;
};

/** @brief Describe statically linked client actions while retaining their typed execution paths. */
class ClientActionCatalog {
  public:
    /** @brief Represent an environment with no declared client actions. */
    ClientActionCatalog() = default;
    /** @brief Validate linked action identities and effects before exposing immutable descriptions.
     */
    template <DeclaredClientAction... Actions> static Result<ClientActionCatalog> from_actions() {
        static constexpr std::array<ClientActionDescription, sizeof...(Actions)> descriptions{
            Actions::description...};
        const std::span<const ClientActionDescription> entries{descriptions};
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto &entry = entries[index];
            const auto preceding = entries.first(index);
            if (entry.id.value.empty() ||
                (entry.effect != ClientActionEffect::prompt &&
                 entry.effect != ClientActionEffect::departure) ||
                std::ranges::find(preceding, entry.id, &ClientActionDescription::id) !=
                    preceding.end())
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "invalid or duplicate client action"});
        }
        return ClientActionCatalog{entries};
    }
    /** @brief Resolve an action identity without allocating or invoking client behavior. */
    bool contains(ClientActionId id) const noexcept {
        return std::ranges::find(descriptions_, id, &ClientActionDescription::id) !=
               descriptions_.end();
    }
    /** @brief Borrow action descriptions backed by their linked definitions' static storage. */
    std::span<const ClientActionDescription> descriptions() const noexcept { return descriptions_; }

  private:
    /** @brief Borrow validated static descriptions without introducing mutable registration state.
     */
    explicit ClientActionCatalog(std::span<const ClientActionDescription> descriptions) noexcept
        : descriptions_(descriptions) {}
    std::span<const ClientActionDescription> descriptions_{}; ///< Immutable linked descriptions.
};
} // namespace tmux_cxx
