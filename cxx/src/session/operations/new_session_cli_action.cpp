#include "session/operations/new_session_cli_action.hpp"

#include "client/client_process.hpp"
#include "client/command_process.hpp"

#include <utility>
#include <vector>

namespace tmux_cxx {
Result<NewSessionCliAction::Request>
NewSessionCliAction::read(std::span<const std::string_view> arguments) {
    return NewSessionOptions::read(arguments);
}

Result<int> NewSessionCliAction::execute(cli::ActionInvocation &invocation, Request request) {
    const ClientProcessOptions options{invocation.endpoint,         invocation.profile,
                                       invocation.input_descriptor, invocation.output_descriptor,
                                       invocation.error_descriptor, invocation.start_policy};
    std::vector<std::string> command{"new-session"};
    if (request.detached)
        command.emplace_back("-d");
    if (request.name) {
        command.emplace_back("-s");
        command.push_back(std::move(*request.name));
    }
    command.emplace_back("--");
    command.push_back(std::move(request.command));
    return request.detached ? run_command_process(options, command)
                            : run_client_process(options, command);
}
} // namespace tmux_cxx
