#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>

#include "protocol/native/framing.hpp"

namespace tmux_cxx {
UnlockWaitChannel::Request UnlockWaitChannel::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string()};
}
protocol::native::OperationReply UnlockWaitChannel::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
