#pragma once

#include <tmux_cxx/identity.hpp>

#include <optional>

namespace tmux_cxx::commands {
/** @brief Retain a session-qualified window membership and pane without borrowing live entities. */
struct CommandTarget {
    SessionId session;        ///< Session owning this exact window membership.
    WindowLinkId window_link; ///< Session-local membership reaching the shared window.
    WindowId window;          ///< Shared window containing the target pane.
    PaneId pane;              ///< Pane selected by this context, independently of entity selection.
};

/** @brief Own one admission's invoking client and default target across commands and suspension. */
struct CommandContext {
    std::optional<ClientId> client =
        std::nullopt; ///< Absent for server-owned work; never a fake client.
    std::optional<CommandTarget> current =
        std::nullopt;          ///< Candidate default target revalidated when used.
    unsigned source_depth = 0; ///< Sourced-file ancestry; bounded independently of queue ownership.
};
} // namespace tmux_cxx::commands
