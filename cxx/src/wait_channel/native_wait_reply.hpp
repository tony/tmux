#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/wait_channel/wait_channel_wait.hpp>

namespace tmux_cxx {
/** @brief Encode a completed native wait or retain its typed registration through pending delivery.
 */
protocol::native::OperationReply write_wait_channel_reply(WaitChannelWait wait);
} // namespace tmux_cxx
