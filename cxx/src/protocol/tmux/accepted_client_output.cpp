#include "protocol/tmux/accepted_client_protocol.hpp"

#include "protocol/tmux/control/limits.hpp"
#include "protocol/tmux/payload_codec.hpp"

#include <stdexcept>
#include <utility>

namespace tmux_cxx::protocol::tmux {
bool AcceptedClientProtocol::command_output_waiting() const {
    if (const auto *running = std::get_if<RunningCommandListPhase>(&phase_)) {
        for (const auto &stream : running->output) {
            if (stream.state == CommandOutputStream::State::awaiting_acknowledgement) {
                return true;
            }
        }
    }
    return false;
}

void AcceptedClientProtocol::queue_command_output(std::string bytes, bool succeeded) {
    if (bytes.empty()) {
        return;
    }
    auto &running = std::get<RunningCommandListPhase>(phase_);
    const auto retained =
        running.output[0].pending_bytes.size() + running.output[1].pending_bytes.size();
    if (bytes.size() > control::maximum_output_bytes - retained) {
        throw std::length_error("stock command output exceeds retained capacity");
    }
    auto &stream = running.output[succeeded ? 0 : 1];
    if (stream.state == CommandOutputStream::State::closed) {
        throw std::logic_error("startup command tried to reopen a closed standard descriptor");
    }
    stream.pending_bytes.append(bytes);
    if (stream.state == CommandOutputStream::State::unopened) {
        stream.identity = succeeded ? 1U : 2U;
        HostPayloadWriter open(running.admission.profile);
        open.write_u32(stream.identity);
        open.write_u32(succeeded ? 1 : 2);
        open.write_u32(0);
        queue_server_frame(encode_imsg(message_number(TmuxMessage::write_open), open.bytes(),
                                       running.admission.profile));
        stream.state = CommandOutputStream::State::awaiting_acknowledgement;
    } else if (stream.state == CommandOutputStream::State::writable) {
        flush_command_output(stream);
    }
}

void AcceptedClientProtocol::flush_command_output(CommandOutputStream &stream) {
    const auto &profile = std::get<RunningCommandListPhase>(phase_).admission.profile;
    for (std::size_t offset = 0; offset < stream.pending_bytes.size(); offset += 8192) {
        HostPayloadWriter data(profile);
        data.write_u32(stream.identity);
        data.write_bytes(std::string_view(stream.pending_bytes).substr(offset, 8192));
        queue_server_frame(
            encode_imsg(message_number(TmuxMessage::write_data), data.bytes(), profile));
    }
    stream.pending_bytes.clear();
}

void AcceptedClientProtocol::close_command_output() {
    auto &running = std::get<RunningCommandListPhase>(phase_);
    for (auto &stream : running.output) {
        if (stream.state == CommandOutputStream::State::awaiting_acknowledgement) {
            throw std::logic_error("command output cannot close before its acknowledgement");
        }
        if (stream.state == CommandOutputStream::State::writable) {
            HostPayloadWriter close(running.admission.profile);
            close.write_u32(stream.identity);
            queue_server_frame(encode_imsg(message_number(TmuxMessage::write_close), close.bytes(),
                                           running.admission.profile));
            stream.state = CommandOutputStream::State::closed;
        }
    }
}

void AcceptedClientProtocol::finish_command_list() {
    auto *running = std::get_if<RunningCommandListPhase>(&phase_);
    if (!running || command_output_waiting()) {
        return;
    }
    close_command_output();
    const auto status = running->exit_status;
    const auto attached = running->attached;
    if (attached) {
        auto admission = std::move(running->admission);
        phase_.emplace<AttachedTerminalPhase>(std::move(admission));
    } else {
        queue_command_exit(status);
    }
}
} // namespace tmux_cxx::protocol::tmux
