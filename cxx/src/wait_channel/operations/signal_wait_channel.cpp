#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<SignalWaitChannel::Response> SignalWaitChannel::execute(Server &server, Request request) {
    return server.signal_wait_channel(request.channel);
}
} // namespace tmux_cxx
