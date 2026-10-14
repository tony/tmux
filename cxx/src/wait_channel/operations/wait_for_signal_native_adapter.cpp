#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include "protocol/native/framing.hpp"

#include "wait_channel/native_wait_reply.hpp"

#include <utility>

namespace tmux_cxx {
WaitForSignal::Request WaitForSignal::read(protocol::native::NativePayloadReader &reader) {
    auto channel = reader.string();
    const auto timeout_ms = reader.u32();
    return {std::move(channel), timeout_ms};
}
protocol::native::OperationReply WaitForSignal::write(Response response) {
    return write_wait_channel_reply(std::move(response));
}
} // namespace tmux_cxx
