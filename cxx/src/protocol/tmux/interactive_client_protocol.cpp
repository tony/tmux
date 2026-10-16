#include "protocol/tmux/interactive_client_protocol.hpp"

#include "protocol/tmux/payload_codec.hpp"

#include <algorithm>
#include <cerrno>
#include <exception>

namespace tmux_cxx::protocol::tmux {
namespace {
constexpr std::size_t turn_output_limit = 64 * 1024; ///< Bound one process-side delivery turn.
constexpr std::size_t pre_attachment_output_limit = 1024 * 1024;
///< Bound cumulative command output while the server has not attached the terminal.

/** @brief Decode the stock optional status and final-NUL-clamped exit message. */
InteractiveClientProtocol::Exit decode_exit(const TmuxProtocolProfile &profile,
                                            std::span<const std::uint8_t> payload) {
    InteractiveClientProtocol::Exit result{0, {}};
    if (payload.empty())
        return result;
    HostPayloadReader status(profile, payload.first(profile.payload_abi.int_bytes));
    result.status = static_cast<std::int32_t>(status.read_u32());
    const auto message = payload.subspan(profile.payload_abi.int_bytes);
    if (!message.empty()) {
        result.reason.assign(reinterpret_cast<const char *>(message.data()), message.size());
        result.reason.back() = '\0';
        result.reason.resize(result.reason.find('\0'));
    }
    return result;
}
} // namespace

Result<std::vector<StockClientFrame>>
InteractiveClientProtocol::begin(const StockClientIdentification &identification,
                                 std::span<const std::string> arguments) {
    try {
        if (phase() != Phase::before_begin)
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "interactive client was already started"});
        auto frames = encode_stock_client_identification(profile_, identification);
        if (!frames)
            return std::unexpected(frames.error());
        const auto command = encode_command_arguments(profile_, arguments);
        if (!command)
            return std::unexpected(command.error());
        frames->push_back(encode_stock_client_frame(profile_, TmuxMessage::command, *command));
        client_flags_ = identification.client_flags;
        state_ = Awaiting{};
        return frames;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

InteractiveClientProtocol::Phase InteractiveClientProtocol::phase() const noexcept {
    if (std::holds_alternative<BeforeBegin>(state_))
        return Phase::before_begin;
    if (std::holds_alternative<Awaiting>(state_))
        return Phase::awaiting;
    if (std::holds_alternative<Attached>(state_))
        return Phase::attached;
    if (std::holds_alternative<Suspended>(state_))
        return Phase::suspended;
    if (std::holds_alternative<Exiting>(state_))
        return Phase::exiting;
    return Phase::finished;
}

Result<void> InteractiveClientProtocol::open_output_stream(std::span<const std::uint8_t> payload,
                                                           ServerTrafficOutcome &outcome) {
    if (phase() != Phase::awaiting)
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "stock server opened output after attachment"});
    const auto fields_size = 3 * profile_.payload_abi.int_bytes;
    HostPayloadReader fields(profile_, payload.first(fields_size));
    const auto stream = fields.read_u32();
    const auto descriptor = fields.read_u32();
    const auto flags = fields.read_u32();
    const auto path = payload.subspan(fields_size);
    const bool standard_path = path.empty() || (path.size() == 2 && path[0] == '-' && path[1] == 0);
    std::uint32_t error = 0;
    if (std::ranges::find(streams_, stream, &OpenStream::id) != streams_.end())
        error = EBUSY;
    else if (!standard_path || flags != 0 || stream != descriptor ||
             (descriptor != 1 && descriptor != 2))
        error = ENOTSUP;
    else
        streams_.push_back({stream, descriptor == 1 ? OutputDestination::standard_output
                                                    : OutputDestination::standard_error});
    HostPayloadWriter reply(profile_);
    reply.write_u32(stream);
    reply.write_u32(error);
    outcome.client_replies.push_back(
        encode_stock_client_frame(profile_, TmuxMessage::write_ready, reply.bytes()));
    return {};
}

Result<void> InteractiveClientProtocol::receive_output(std::span<const std::uint8_t> payload,
                                                       ServerTrafficOutcome &outcome,
                                                       std::size_t &output_bytes) {
    HostPayloadReader fields(profile_, payload.first(profile_.payload_abi.int_bytes));
    const auto stream = std::ranges::find(streams_, fields.read_u32(), &OpenStream::id);
    if (stream == streams_.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "stock server wrote an unknown output stream"});
    const auto data = payload.subspan(profile_.payload_abi.int_bytes);
    if (data.size() > turn_output_limit - output_bytes ||
        (phase() == Phase::awaiting &&
         data.size() > pre_attachment_output_limit - pre_attachment_output_bytes_))
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "interactive client output exceeds capacity"});
    output_bytes += data.size();
    if (phase() == Phase::awaiting)
        pre_attachment_output_bytes_ += data.size();
    if (!data.empty())
        outcome.output.push_back({stream->destination, Bytes(data.begin(), data.end())});
    return {};
}

Result<void> InteractiveClientProtocol::close_output_stream(std::span<const std::uint8_t> payload) {
    HostPayloadReader fields(profile_, payload);
    const auto stream = std::ranges::find(streams_, fields.read_u32(), &OpenStream::id);
    if (stream == streams_.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "stock server closed an unknown output stream"});
    streams_.erase(stream);
    return {};
}

void InteractiveClientProtocol::finish(Exit result, ServerTrafficOutcome &outcome) {
    state_ = Finished{};
    streams_.clear();
    outcome.suspension_requested = false;
    outcome.completed_exit = std::move(result);
}

Result<void> InteractiveClientProtocol::handle_server_message(TmuxMessage message,
                                                              std::span<const std::uint8_t> payload,
                                                              ServerTrafficOutcome &outcome,
                                                              std::size_t &output_bytes) {
    switch (message) {
    case TmuxMessage::write_open:
        return open_output_stream(payload, outcome);
    case TmuxMessage::write_data:
        return receive_output(payload, outcome, output_bytes);
    case TmuxMessage::write_close:
        return close_output_stream(payload);
    case TmuxMessage::read_open: {
        if (phase() != Phase::awaiting)
            break;
        HostPayloadReader request(profile_, payload.first(profile_.payload_abi.int_bytes));
        HostPayloadWriter reply(profile_);
        reply.write_u32(request.read_u32());
        reply.write_u32(ENOTSUP);
        outcome.client_replies.push_back(
            encode_stock_client_frame(profile_, TmuxMessage::read_done, reply.bytes()));
        return {};
    }
    case TmuxMessage::read_cancel:
        if (phase() == Phase::awaiting)
            return {};
        break;
    case TmuxMessage::flags: {
        HostPayloadReader flags(profile_, payload);
        client_flags_ = flags.read_u64();
        return {};
    }
    case TmuxMessage::ready:
        if (phase() != Phase::awaiting)
            break;
        outcome.attachment_started = true;
        if (std::get<Awaiting>(state_).exit_requested) {
            outcome.client_replies.push_back(
                encode_stock_client_frame(profile_, TmuxMessage::exiting));
            state_ = Exiting{{1, "terminated"}};
        } else {
            outcome.client_replies.push_back(
                encode_stock_client_frame(profile_, TmuxMessage::resize));
            state_ = Attached{};
        }
        return {};
    case TmuxMessage::suspend:
        if (phase() == Phase::exiting)
            return {};
        if (phase() != Phase::attached)
            break;
        state_ = Suspended{};
        outcome.suspension_requested = true;
        return {};
    case TmuxMessage::detach:
    case TmuxMessage::detachkill:
        if (phase() == Phase::exiting)
            return {};
        if (phase() == Phase::awaiting || phase() == Phase::attached ||
            phase() == Phase::suspended) {
            outcome.client_replies.push_back(
                encode_stock_client_frame(profile_, TmuxMessage::exiting));
            state_ =
                Exiting{{0, message == TmuxMessage::detach ? "detached" : "detached and SIGHUP"}};
            outcome.suspension_requested = false;
            return {};
        }
        break;
    case TmuxMessage::exit:
    case TmuxMessage::shutdown:
        if (phase() == Phase::awaiting) {
            finish(std::get<Awaiting>(state_).exit_requested ? Exit{1, "terminated"}
                                                             : decode_exit(profile_, payload),
                   outcome);
            return {};
        }
        if (phase() == Phase::attached || phase() == Phase::suspended ||
            phase() == Phase::exiting) {
            if (message == TmuxMessage::shutdown && !payload.empty())
                return std::unexpected(
                    TmuxError{TmuxErrorCode::protocol, "attached shutdown payload is not empty"});
            if (phase() == Phase::exiting)
                return {};
            auto result = message == TmuxMessage::shutdown ? Exit{1, "server exited"}
                                                           : decode_exit(profile_, payload);
            if (message == TmuxMessage::exit && payload.size() <= profile_.payload_abi.int_bytes)
                result.reason = "exited";
            outcome.client_replies.push_back(
                encode_stock_client_frame(profile_, TmuxMessage::exiting));
            state_ = Exiting{std::move(result)};
            outcome.suspension_requested = false;
            return {};
        }
        break;
    case TmuxMessage::exited:
        if (auto *exiting = std::get_if<Exiting>(&state_)) {
            finish(std::move(exiting->result), outcome);
            return {};
        }
        break;
    case TmuxMessage::version:
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "stock server rejected the selected profile"});
    default:
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "stock server message is outside attachment mode"});
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::protocol, "stock server message is invalid in the current phase"});
}

Result<InteractiveClientProtocol::ServerTrafficOutcome>
InteractiveClientProtocol::receive_server_traffic(std::span<const std::uint8_t> server_bytes) {
    try {
        if (phase() == Phase::before_begin || phase() == Phase::finished)
            return std::unexpected(TmuxError{TmuxErrorCode::protocol,
                                             "stock server traffic arrived outside attachment"});
        const auto input_limit = turn_output_limit + profile_.max_frame_bytes;
        if (inbound_.size() > input_limit || server_bytes.size() > input_limit - inbound_.size())
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "interactive client input exceeds capacity"});
        inbound_.insert(inbound_.end(), server_bytes.begin(), server_bytes.end());
        ServerTrafficOutcome outcome;
        std::size_t output_bytes = 0;
        while (inbound_.size() >= imsg_header_bytes && phase() != Phase::finished) {
            const auto header = decode_imsg_header(inbound_);
            if (!header)
                return std::unexpected(header.error());
            if ((header->version & profile_.version_mask) != profile_.protocol_version)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::unsupported, "stock server protocol version differs"});
            if (inbound_.size() < header->length)
                break;
            const auto payload =
                std::span(inbound_).subspan(imsg_header_bytes, header->length - imsg_header_bytes);
            if (auto validation = validate_server_message(profile_, *header, payload); !validation)
                return std::unexpected(validation.error());
            if (auto handled = handle_server_message(static_cast<TmuxMessage>(header->type),
                                                     payload, outcome, output_bytes);
                !handled)
                return std::unexpected(handled.error());
            inbound_.erase(inbound_.begin(), inbound_.begin() + header->length);
        }
        if (phase() == Phase::finished && !inbound_.empty())
            return std::unexpected(TmuxError{TmuxErrorCode::protocol,
                                             "stock server sent traffic after attachment exit"});
        return outcome;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

Result<std::vector<StockClientFrame>> InteractiveClientProtocol::request_exit() {
    try {
        if (auto *awaiting = std::get_if<Awaiting>(&state_)) {
            awaiting->exit_requested = true;
            return std::vector<StockClientFrame>{};
        }
        if (phase() == Phase::exiting)
            return std::vector<StockClientFrame>{};
        if (phase() != Phase::attached && phase() != Phase::suspended)
            return std::unexpected(TmuxError{TmuxErrorCode::protocol,
                                             "interactive client cannot exit before attachment"});
        std::vector<StockClientFrame> frames{
            encode_stock_client_frame(profile_, TmuxMessage::exiting)};
        state_ = Exiting{{1, "terminated"}};
        return frames;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

Result<std::vector<StockClientFrame>> InteractiveClientProtocol::resume() {
    try {
        if (phase() == Phase::awaiting || phase() == Phase::exiting)
            return std::vector<StockClientFrame>{};
        if (phase() != Phase::attached && phase() != Phase::suspended)
            return std::unexpected(TmuxError{
                TmuxErrorCode::protocol, "interactive client cannot resume outside attachment"});
        std::vector<StockClientFrame> frames{
            encode_stock_client_frame(profile_, TmuxMessage::wakeup)};
        state_ = Attached{};
        return frames;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

Result<std::vector<StockClientFrame>> InteractiveClientProtocol::resize() {
    try {
        if (phase() == Phase::awaiting || phase() == Phase::exiting)
            return std::vector<StockClientFrame>{};
        if (phase() != Phase::attached && phase() != Phase::suspended)
            return std::unexpected(TmuxError{
                TmuxErrorCode::protocol, "interactive client cannot resize outside attachment"});
        return std::vector<StockClientFrame>{
            encode_stock_client_frame(profile_, TmuxMessage::resize)};
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}
} // namespace tmux_cxx::protocol::tmux
