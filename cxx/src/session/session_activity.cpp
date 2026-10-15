#include "session/session_activity.hpp"

#include "server/state.hpp"

namespace tmux_cxx {
void SessionActivity::record(Server &server, SessionId session) noexcept {
    const auto entry = server.state_->sessions.find(session);
    if (entry != server.state_->sessions.end())
        entry->second.activity = ++server.state_->session_activity;
}
} // namespace tmux_cxx
