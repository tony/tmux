#include "session/operations/new_session_cli_action.hpp"

#include "client/client_process.hpp"
#include "client/command_process.hpp"
#include "session/new_session_options.hpp"

#include <utility>
#include <vector>

namespace tmux_cxx {
Result<NewSessionCliAction::Request>
NewSessionCliAction::read(std::span<const std::string_view> arguments) {
    const auto options = NewSessionOptions::read(arguments);
    if (!options)
        return std::unexpected(options.error());
    std::vector<std::string> command{"new-session"};
    command.insert(command.end(), arguments.begin(), arguments.end());
    return Request{std::move(command), options->detached};
}

Result<int> NewSessionCliAction::execute(cli::ActionInvocation &invocation, Request request) {
    const ClientProcessOptions options{invocation.endpoint,         invocation.profile,
                                       invocation.input_descriptor, invocation.output_descriptor,
                                       invocation.error_descriptor, invocation.start_policy};
    return request.detached ? run_command_process(options, request.command)
                            : run_client_process(options, request.command);
}
} // namespace tmux_cxx
