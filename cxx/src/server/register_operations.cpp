#include "server/register_operations.hpp"

#include <tmux_cxx/server/operations/read_startup_configuration.hpp>

namespace tmux_cxx {
Result<void> register_server_operations(protocol::native::OperationRegistry &registry) {
    return registry.add<ReadStartupConfiguration>();
}
} // namespace tmux_cxx
