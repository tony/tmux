#include <tmux_cxx/wait_channel/operations/lock_wait_channel.hpp>

#include "protocol/native/framing.hpp"

#include "wait_channel/native_wait_reply.hpp"

#include <utility>

namespace tmux_cxx {
LockWaitChannel::Request LockWaitChannel::read(protocol::native::NativePayloadReader &reader) {
    auto channel = reader.string();
    const auto timeout_ms = reader.u32();
    return {std::move(channel), timeout_ms};
}
protocol::native::OperationReply LockWaitChannel::write(Response response) {
    return write_wait_channel_reply(std::move(response));
}
} // namespace tmux_cxx
