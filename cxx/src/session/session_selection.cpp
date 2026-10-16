#include "session/session_selection.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<SessionId> SessionSelection::attachment_target(const Server &server,
                                                      std::optional<ClientId> client) {
    if (client) {
        const auto invoking = server.state_->clients.find(*client);
        if (invoking == server.state_->clients.end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
        if (invoking->second->session &&
            server.state_->sessions.contains(*invoking->second->session))
            return *invoking->second->session;
    }
    auto preferred = server.state_->sessions.end();
    bool preferred_attached = false;
    for (auto candidate = server.state_->sessions.begin();
         candidate != server.state_->sessions.end(); ++candidate) {
        bool attached = false;
        for (const auto &[id, connected] : server.state_->clients) {
            (void)id;
            if (connected->session == candidate->first) {
                attached = true;
                break;
            }
        }
        if (preferred == server.state_->sessions.end() || (preferred_attached && !attached) ||
            (preferred_attached == attached &&
             (candidate->second.activity > preferred->second.activity ||
              (candidate->second.activity == preferred->second.activity &&
               candidate->second.name < preferred->second.name)))) {
            preferred = candidate;
            preferred_attached = attached;
        }
    }
    if (preferred == server.state_->sessions.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "no sessions"});
    return preferred->first;
}

Result<SessionId> SessionSelection::most_recent(const Server &server,
                                                std::optional<WindowId> containing_window) {
    auto preferred = server.state_->sessions.end();
    for (auto candidate = server.state_->sessions.begin();
         candidate != server.state_->sessions.end(); ++candidate) {
        if (containing_window &&
            std::ranges::none_of(
                candidate->second.windows,
                /** @brief Restrict session candidates to live memberships of the requested window.
                 */
                [&](const auto &membership) {
                    return server.state_->window_links.at(membership.second).window ==
                           *containing_window;
                }))
            continue;
        if (preferred == server.state_->sessions.end() ||
            candidate->second.activity > preferred->second.activity ||
            (candidate->second.activity == preferred->second.activity &&
             candidate->second.name < preferred->second.name))
            preferred = candidate;
    }
    if (preferred == server.state_->sessions.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "no sessions"});
    return preferred->first;
}
} // namespace tmux_cxx
