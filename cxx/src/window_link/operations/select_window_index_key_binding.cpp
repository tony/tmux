#include "window_link/operations/select_window_index_key_binding.hpp"
#include "client/client_command_queue.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
select_window_index_for_key(key_table::KeyBindingInvocation &invocation, std::uint32_t index) {
    return ClientCommandQueue::enqueue_key_commands(
        invocation, std::vector<std::string>{std::string(SelectWindowCommand::description.name),
                                             "-t", ":=" + std::to_string(index)});
}
} // namespace tmux_cxx
