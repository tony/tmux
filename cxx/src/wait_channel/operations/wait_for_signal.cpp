#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<WaitForSignal::Response> WaitForSignal::execute(Server &server, Request request) {
    return server.wait_for_signal(request.channel, request.timeout_ms);
}
} // namespace tmux_cxx
