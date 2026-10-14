#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>

#include "protocol/native/framing.hpp"

namespace tmux_cxx {
SignalWaitChannel::Request SignalWaitChannel::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string()};
}
protocol::native::OperationReply SignalWaitChannel::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
