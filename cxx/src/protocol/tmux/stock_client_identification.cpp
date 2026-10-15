#include "protocol/tmux/stock_client_identification.hpp"

#include "protocol/tmux/payload_codec.hpp"

#include <stdexcept>

namespace tmux_cxx::protocol::tmux {
namespace {
/** @brief Convert a descriptor source into the selected profile's transfer marker. */
DescriptorTransfer descriptor_transfer(StockClientDescriptor descriptor) {
    return descriptor == StockClientDescriptor::none ? DescriptorTransfer::none
                                                     : DescriptorTransfer::follows;
}

/** @brief Expand one profile-declared identification field without performing IO. */
void append_identification_step(const TmuxProtocolProfile &profile,
                                std::vector<StockClientFrame> &frames,
                                const StockClientIdentification &identification,
                                const TmuxIdentificationStep &step) {
    HostPayloadWriter payload(profile);
    switch (step.value) {
    case TmuxIdentificationValue::client_flags:
        if (step.message == TmuxMessage::identify_flags) {
            payload.write_u32(static_cast<std::uint32_t>(identification.client_flags));
        } else {
            payload.write_u64(identification.client_flags);
        }
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::terminal_type:
        payload.write_c_string(identification.terminal_type);
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::terminal_features:
        payload.write_u32(identification.terminal_features);
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::tty_name:
        payload.write_c_string(identification.tty_name);
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::working_directory:
        payload.write_c_string(identification.working_directory);
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::terminal_capabilities:
        for (const auto &capability : identification.terminal_capabilities) {
            HostPayloadWriter capability_payload(profile);
            capability_payload.write_c_string(capability);
            frames.push_back(
                encode_stock_client_frame(profile, step.message, capability_payload.bytes()));
        }
        break;
    case TmuxIdentificationValue::standard_input:
        frames.push_back(encode_stock_client_frame(profile, step.message, {},
                                                   StockClientDescriptor::standard_input));
        break;
    case TmuxIdentificationValue::standard_output:
        frames.push_back(encode_stock_client_frame(profile, step.message, {},
                                                   StockClientDescriptor::standard_output));
        break;
    case TmuxIdentificationValue::process_id:
        payload.write_u32(identification.process_id);
        frames.push_back(encode_stock_client_frame(profile, step.message, payload.bytes()));
        break;
    case TmuxIdentificationValue::environment:
        for (const auto &environment_entry : identification.environment) {
            HostPayloadWriter environment_payload(profile);
            environment_payload.write_c_string(environment_entry);
            frames.push_back(
                encode_stock_client_frame(profile, step.message, environment_payload.bytes()));
        }
        break;
    case TmuxIdentificationValue::completion:
        frames.push_back(encode_stock_client_frame(profile, step.message));
        break;
    }
}

} // namespace

StockClientFrame encode_stock_client_frame(const TmuxProtocolProfile &profile, TmuxMessage message,
                                           const Bytes &payload, StockClientDescriptor descriptor) {
    auto frame_bytes =
        encode_imsg(message_number(message), payload, profile, descriptor_transfer(descriptor));
    const auto decoded_header = decode_imsg_header(frame_bytes);
    if (!decoded_header) {
        throw std::logic_error(decoded_header.error().message);
    }
    const auto validation = validate_client_message(
        profile, *decoded_header,
        std::span(frame_bytes).subspan(imsg_header_bytes, frame_bytes.size() - imsg_header_bytes));
    if (!validation) {
        throw std::logic_error(validation.error().message);
    }
    return {std::move(frame_bytes), descriptor};
}

Result<std::vector<StockClientFrame>>
encode_stock_client_identification(const TmuxProtocolProfile &profile,
                                   const StockClientIdentification &identification) {
    try {
        std::vector<StockClientFrame> frames;
        std::size_t bytes = 0;
        for (const auto &step : profile.identification.sequence) {
            const auto begin = frames.size();
            append_identification_step(profile, frames, identification, step);
            for (std::size_t index = begin; index < frames.size(); ++index) {
                if (frames[index].bytes.size() > profile.identification.max_bytes - bytes)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::invalid_argument,
                                  "stock identification exceeds its profile bound"});
                bytes += frames[index].bytes.size();
            }
        }
        return frames;
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}
} // namespace tmux_cxx::protocol::tmux
