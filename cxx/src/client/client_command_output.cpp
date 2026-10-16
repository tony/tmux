#include "client/client_command_output.hpp"

#include "client/client.hpp"
#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "pane/pane_hooks.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<void> ClientCommandOutput::deliver(Server &server, ClientId client_id,
                                          const Result<commands::CommandOutcome> &result) {
    if (result && result->output.empty())
        return {};
    const auto entry = server.state_->clients.find(client_id);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &client = *entry->second;
    if (!client.session || !client.terminal || !client.terminal->active())
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "client has no active terminal"});
    if (!result) {
        const auto shown = client.status.show_error(result.error());
        return shown ? Result<void>{} : std::unexpected(shown.error());
    }
    const auto &session = server.state_->sessions.at(*client.session);
    const auto &link = server.state_->window_links.at(session.current);
    const auto &window = server.state_->windows.at(link.window);
    const auto keys = server.window_mode_keys(window.id);
    if (!keys)
        return std::unexpected(keys.error());
    auto &pane = *server.state_->panes.at(window.active);
    const bool viewing_output = pane.copy_mode && pane.copy_mode->command_output;
    const auto printed = pane.append_command_output(result->output, *keys);
    if (!viewing_output && pane.copy_mode && pane.copy_mode->command_output)
        ServerHookEvents::record(server, pane_hooks::mode_changed, pane.id);
    if (!printed) {
        const auto shown = client.status.show_error(printed.error());
        return shown ? Result<void>{} : std::unexpected(shown.error());
    }
    return {};
}
} // namespace tmux_cxx
