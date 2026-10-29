#include "window_link/operations/previous_window_key_binding.hpp"
#include "client/client_command_queue.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
PreviousWindowKeyBinding::execute(key_table::KeyBindingInvocation &invocation) {
    return ClientCommandQueue::enqueue_key_commands(
        invocation, std::vector<std::string>{std::string(description.command)});
}
} // namespace tmux_cxx
