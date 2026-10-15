#include "client/register_cli_actions.hpp"

#include "client/operations/attach_session_cli_action.hpp"

namespace tmux_cxx {
Result<void> register_client_cli_actions(cli::ActionRegistry &registry) {
    return registry.add<AttachSessionCliAction>();
}
} // namespace tmux_cxx
