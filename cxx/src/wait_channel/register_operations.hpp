#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::protocol::native {
class OperationRegistry;
}
namespace tmux_cxx {
/** @brief Register named-channel waits, signals, and global lock transitions before catalog freeze.
 */
Result<void> register_wait_channel_operations(protocol::native::OperationRegistry &registry);
} // namespace tmux_cxx
