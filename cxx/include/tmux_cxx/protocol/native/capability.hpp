#pragma once

#include <cstdint>

/** @brief Bounded framing and registration for the C++ server's native API. */
namespace tmux_cxx::protocol::native {
/** @brief Identify native server behavior independently of terminal feature flags.
 * @ingroup protocols */
enum class Capability : std::uint64_t {
    session_lifecycle = 1,
    session_names = 2,
    window_links = 4,
    pane_input = 8,
    pane_raw_output = 16,
    pane_output_wait = 32,
    pane_terminal_text = 64,
    client_attachment = 128,
    stock_client_compatibility = 256,
    pane_layout = 512,
    paste_buffers = 1024,
    metadata_observation = 2048,
    session_options = 4096,
    window_lifecycle = 8192,
    window_names = 16384,
    window_options = 32768,
    copy_mode = 65536,
    pane_zoom = 131072,
    wait_channels = 262144,
    startup_configuration = 524288,
    hooks = 1048576,
    key_tables = 2097152,
    hook_diagnostics = 4194304,
};
/** @brief Convert a declared native capability to its stable wire bit. */
constexpr std::uint64_t capability_mask(Capability capability) {
    return static_cast<std::uint64_t>(capability);
}
} // namespace tmux_cxx::protocol::native
