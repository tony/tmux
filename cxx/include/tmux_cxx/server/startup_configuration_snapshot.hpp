#pragma once

#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Distinguish absent, selected, active, and completed startup configuration.
 * @ingroup server */
enum class StartupConfigurationPhase { disabled, configured, running, complete };

/** @brief Copy startup progress and retained causes without consuming diagnostic delivery.
 * @ingroup server */
struct StartupConfigurationSnapshot {
    /** @brief Server lifetime owning this configuration state. */
    std::string server_instance;
    /** @brief Selected startup file's current execution boundary. */
    StartupConfigurationPhase phase;
    /** @brief Ordered retained single-line UTF-8 startup errors, independent of query success. */
    std::vector<std::string> causes;
    /** @brief Additional causes exceeded the server's diagnostic retention bound. */
    bool causes_truncated;
};
} // namespace tmux_cxx
