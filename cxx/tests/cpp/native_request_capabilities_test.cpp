#include "connection/native_server_channel.hpp"

#include <tmux_cxx/pane/operations/select_pane.hpp>

#include <filesystem>
#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Optional request features must be negotiated before opening an operation connection. */
TEST(NativeRequestCapabilities, AdditionalFeaturesRequireServerSupport) {
    const std::string endpoint = "unavailable-native-capabilities.sock";
    ASSERT_FALSE(std::filesystem::exists(endpoint));
    NativeServerChannel channel(endpoint);
    const auto baseline = SelectPane::description;
    channel.negotiated_handshake =
        protocol::native::NativeHandshake{protocol::native::protocol_version,
                                          protocol::native::max_payload,
                                          baseline.required_capabilities,
                                          {{baseline.id, std::string(baseline.name),
                                            baseline.effect, baseline.required_capabilities}}};
    protocol::native::NativePayloadWriter request;
    request.u64(1);
    request.u16(1);
    const auto rejected = channel.invoke_operation(
        baseline, request, {},
        protocol::native::capability_mask(protocol::native::Capability::pane_zoom));
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::unsupported);
    EXPECT_EQ(rejected.error().operation, baseline.name);
    protocol::native::NativePayloadWriter ordinary_request;
    ordinary_request.u64(1);
    const auto ordinary = channel.invoke_operation(baseline, std::move(ordinary_request));
    ASSERT_FALSE(ordinary);
    EXPECT_EQ(ordinary.error().code, TmuxErrorCode::io);
}

/** @brief Additional features preserve exact operation metadata while admitting supported requests.
 */
TEST(NativeRequestCapabilities, AdditionalFeaturesKeepBaselineMetadataExact) {
    const std::string endpoint = "unavailable-native-capabilities.sock";
    ASSERT_FALSE(std::filesystem::exists(endpoint));
    NativeServerChannel channel(endpoint);
    const auto baseline = SelectPane::description;
    const auto feature = protocol::native::capability_mask(protocol::native::Capability::pane_zoom);
    channel.negotiated_handshake =
        protocol::native::NativeHandshake{protocol::native::protocol_version,
                                          protocol::native::max_payload,
                                          baseline.required_capabilities | feature,
                                          {{baseline.id, std::string(baseline.name),
                                            baseline.effect, baseline.required_capabilities}}};
    channel.negotiated_handshake->operations.front().required_capabilities |= feature;
    protocol::native::NativePayloadWriter request;
    request.u64(1);
    request.u16(1);
    const auto mismatch = channel.invoke_operation(baseline, request, {}, feature);
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error().code, TmuxErrorCode::protocol);
    channel.negotiated_handshake->operations.front().required_capabilities =
        baseline.required_capabilities;
    const auto admitted = channel.invoke_operation(baseline, std::move(request), {}, feature);
    ASSERT_FALSE(admitted);
    EXPECT_EQ(admitted.error().code, TmuxErrorCode::io);
}
} // namespace tmux_cxx
