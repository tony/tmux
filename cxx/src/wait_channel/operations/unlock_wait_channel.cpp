#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<UnlockWaitChannel::Response> UnlockWaitChannel::execute(Server &server, Request request) {
    return server.unlock_wait_channel(request.channel);
}
} // namespace tmux_cxx
