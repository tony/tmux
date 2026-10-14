#include <tmux_cxx/wait_channel/operations/lock_wait_channel.hpp>

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<LockWaitChannel::Response> LockWaitChannel::execute(Server &server, Request request) {
    return server.lock_wait_channel(request.channel, request.timeout_ms);
}
} // namespace tmux_cxx
