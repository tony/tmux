#include "client/operations/attach_session_cli_action.hpp"

#include "client/client_process.hpp"

#include <utility>
#include <vector>

namespace tmux_cxx {
Result<AttachSessionCliAction::Request>
AttachSessionCliAction::read(std::span<const std::string_view> arguments) {
    if (arguments.empty())
        return Request{};
    if (arguments.size() != 2 || arguments[0] != "-t" || arguments[1].empty() ||
        arguments[1].find('\0') != arguments[1].npos)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "supported syntax: attach-session [-t TARGET]"});
    return Request{std::string(arguments[1])};
}

Result<int> AttachSessionCliAction::execute(cli::ActionInvocation &invocation, Request request) {
    const ClientProcessOptions options{invocation.endpoint,         invocation.profile,
                                       invocation.input_descriptor, invocation.output_descriptor,
                                       invocation.error_descriptor, invocation.start_policy};
    std::vector<std::string> command{"attach-session"};
    if (request.target) {
        command.emplace_back("-t");
        command.push_back(std::move(*request.target));
    }
    return run_client_process(options, command);
}
} // namespace tmux_cxx
