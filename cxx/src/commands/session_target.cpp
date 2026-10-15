#include "session_target.hpp"
#include "session/session_selection.hpp"

#include <algorithm>
#include <charconv>

namespace tmux_cxx::commands {
Result<SessionId> resolve_session_target(const Server &server, std::string_view target) {
    if (target.starts_with('$')) {
        const auto digits = target.substr(1);
        std::uint64_t identity = 0;
        const auto [end, error] =
            std::from_chars(digits.data(), digits.data() + digits.size(), identity);
        if (error == std::errc{} && end == digits.data() + digits.size()) {
            for (const auto &session : server.sessions()) {
                if (session.id.value == identity) {
                    return session.id;
                }
            }
        }
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "session identity no longer exists"});
    }
    for (const auto &session : server.sessions()) {
        if (session.name == target) {
            return session.id;
        }
    }
    return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
}

Result<SessionId> resolve_session_target(const Server &server, const CommandContext &context) {
    if (context.current) {
        auto valid = command_target_is_live(server, *context.current);
        if (!valid)
            return std::unexpected(valid.error());
        if (*valid)
            return context.current->session;
    }
    if (context.client) {
        const auto clients = server.clients();
        const auto client = std::ranges::find(clients, *context.client, &ClientSnapshot::id);
        if (client == clients.end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
        if (client->session)
            return *client->session;
    }
    return SessionSelection::most_recent(server);
}
} // namespace tmux_cxx::commands
