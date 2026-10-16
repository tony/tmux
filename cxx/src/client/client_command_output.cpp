#include "client/client_command_output.hpp"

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
    const auto printed =
        server.state_->panes.at(window.active)->append_command_output(result->output, *keys);
    if (!printed) {
        const auto shown = client.status.show_error(printed.error());
        return shown ? Result<void>{} : std::unexpected(shown.error());
    }
    return {};
}
} // namespace tmux_cxx
