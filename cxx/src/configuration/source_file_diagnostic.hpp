#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::configuration {
/** @brief Distinguish acquisition failures from causes produced while preparing configuration. */
enum class SourceFileDiagnosticOrigin {
    read,         ///< File acquisition failed without creating a configuration parse cause.
    configuration ///< Configuration parsing or supported-delivery validation failed.
};
/** @brief Deliver one deferred source-file cause without failing the caller's command group. */
struct SourceFileDiagnostic {
    TmuxError error; ///< Bounded cause delivered once without a command guard.
    SourceFileDiagnosticOrigin origin = SourceFileDiagnosticOrigin::configuration;
    ///< Select ordinary error text or a configuration-error notification.
};
} // namespace tmux_cxx::configuration
