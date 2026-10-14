#include "wait_channel/register_operations.hpp"

#include "protocol/native/operation_registry.hpp"
#include <tmux_cxx/wait_channel/operations/lock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

namespace tmux_cxx {
Result<void> register_wait_channel_operations(protocol::native::OperationRegistry &registry) {
    if (auto registered = registry.add<WaitForSignal>(); !registered)
        return registered;
    if (auto registered = registry.add<SignalWaitChannel>(); !registered)
        return registered;
    if (auto registered = registry.add<LockWaitChannel>(); !registered)
        return registered;
    return registry.add<UnlockWaitChannel>();
}
} // namespace tmux_cxx
