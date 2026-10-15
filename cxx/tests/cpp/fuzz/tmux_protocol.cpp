#include "protocol/tmux/control/command_line.hpp"
#include "protocol/tmux/imsg_codec.hpp"
#include "protocol/tmux/interactive_client_protocol.hpp"
#include "protocol/tmux/payload_codec.hpp"
#include <tmux_cxx/protocol/tmux/stock_profile_detector.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>

namespace {
/** @brief Exercise fragmented server traffic before and after an explicit READY transition. */
void fuzz_interactive_client(const tmux_cxx::protocol::tmux::TmuxProtocolProfile &profile,
                             std::span<const std::uint8_t> input, bool attached) {
    namespace stock = tmux_cxx::protocol::tmux;
    stock::InteractiveClientProtocol client(profile);
    const std::array<std::string, 1> command{"attach-session"};
    if (!client.begin({}, command))
        std::abort();
    if (attached) {
        const auto ready =
            stock::encode_imsg(stock::message_number(stock::TmuxMessage::ready), {}, profile);
        const auto prefix = client.receive_server_traffic(std::span(ready).first(7));
        const auto completed = client.receive_server_traffic(std::span(ready).subspan(7));
        if (!prefix || !completed ||
            client.phase() != stock::InteractiveClientProtocol::Phase::attached ||
            completed->client_replies.size() != 1 ||
            completed->client_replies.front().bytes !=
                stock::encode_imsg(stock::message_number(stock::TmuxMessage::resize), {}, profile))
            std::abort();
    }
    for (std::size_t offset = 0; offset < input.size();) {
        const auto count = std::min<std::size_t>(1 + offset % 31, input.size() - offset);
        const auto outcome = client.receive_server_traffic(input.subspan(offset, count));
        if (!outcome)
            return;
        if (outcome->completed_exit) {
            if (client.phase() != stock::InteractiveClientProtocol::Phase::finished)
                std::abort();
            return;
        }
        if (outcome->suspension_requested && !client.resume())
            std::abort();
        offset += count;
    }
}
} // namespace

/** @brief Fuzz bounded stock framing, command arguments, and outbound interactive state.
 *
 * Unexpected exceptions abort this isolated protocol test. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) noexcept try {
    namespace stock = tmux_cxx::protocol::tmux;
    if (size > 4096) {
        return 0;
    }
    const std::span input(data, size);
    stock::StockProfileDetector detector;
    const auto detection = detector.observe(input);
    const auto header = stock::decode_imsg_header(input);
    if (detection.status == stock::StockProfileDetectionStatus::matched &&
        (!header || !detection.profile || !header->layout ||
         *header->layout != detection.profile->layout)) {
        std::abort();
    }
    if (header) {
        const auto profile = header->layout == stock::modern_profile.layout ? stock::modern_profile
                                                                            : stock::legacy_profile;
        const auto payload = input.subspan(stock::imsg_header_bytes);
        const stock::Bytes copied(payload.begin(), payload.end());
        const auto descriptor = header->has_descriptor ? stock::DescriptorTransfer::follows
                                                       : stock::DescriptorTransfer::none;
        const auto encoded = stock::encode_imsg(header->type, copied, profile, descriptor);
        const auto decoded = stock::decode_imsg_header(encoded);
        if (!decoded || decoded->type != header->type || decoded->length != encoded.size() ||
            decoded->has_descriptor != header->has_descriptor) {
            std::abort();
        }
    }
    if (const auto arguments = stock::decode_command_arguments(stock::legacy_profile, input)) {
        const auto encoded = stock::encode_command_arguments(stock::legacy_profile, *arguments);
        if (!encoded || !std::ranges::equal(*encoded, input)) {
            std::abort();
        }
    }
    (void)tmux_cxx::protocol::tmux::control::parse_command_list(
        std::string_view(reinterpret_cast<const char *>(data), size));
    for (const auto &profile : {stock::legacy_profile, stock::modern_profile}) {
        fuzz_interactive_client(profile, input, false);
        fuzz_interactive_client(profile, input, true);
    }
    return 0;
} catch (...) {
    std::abort();
}
