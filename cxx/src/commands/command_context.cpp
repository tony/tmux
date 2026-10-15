#include "commands/command_context.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>

namespace tmux_cxx::commands {
Result<bool> command_target_is_live(const Server &server, const CommandTarget &target) {
    const auto memberships = server.window_links(target.session);
    if (!memberships) {
        if (memberships.error().code == TmuxErrorCode::not_found)
            return false;
        return std::unexpected(memberships.error());
    }
    const auto membership =
        std::ranges::find(*memberships, target.window_link, &WindowLinkSnapshot::id);
    if (membership == memberships->end() || membership->session != target.session ||
        membership->window != target.window)
        return false;
    const auto panes = server.panes(target.window);
    if (!panes) {
        if (panes.error().code == TmuxErrorCode::not_found)
            return false;
        return std::unexpected(panes.error());
    }
    return std::ranges::find(*panes, target.pane, &PaneSnapshot::id) != panes->end();
}
} // namespace tmux_cxx::commands
