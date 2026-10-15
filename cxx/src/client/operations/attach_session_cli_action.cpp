#include "client/operations/attach_session_cli_action.hpp"

#include "client/client_process.hpp"

#include <array>
#include <utility>

namespace tmux_cxx {
Result<AttachSessionCliAction::Request>
AttachSessionCliAction::read(std::span<const std::string_view> arguments) {
    if (arguments.size() != 2 || arguments[0] != "-t" || arguments[1].empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "supported syntax: attach -t TARGET"});
    return Request{std::string(arguments[1])};
}

Result<int> AttachSessionCliAction::execute(cli::ActionInvocation &invocation, Request request) {
    const ClientProcessOptions options{invocation.socket_path, invocation.profile,
                                       invocation.input_descriptor, invocation.output_descriptor,
                                       invocation.error_descriptor};
    const std::array<std::string, 3> command{"attach-session", "-t", std::move(request.target)};
    return run_client_process(options, command);
}
} // namespace tmux_cxx
