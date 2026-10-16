#pragma once

#include <tmux_cxx/identity.hpp>

#include <variant>

namespace tmux_cxx {
/** @brief Select the server's global session-hook assignments.
 * @ingroup hooks */
struct GlobalSessionHooks {
    /** @brief Compare selections of the same server-global table. */
    bool operator==(const GlobalSessionHooks &) const = default;
};
/** @brief Select global window-hook assignments, also inherited by panes.
 * @ingroup hooks */
struct GlobalWindowHooks {
    /** @brief Compare selections of the same server-global table. */
    bool operator==(const GlobalWindowHooks &) const = default;
};
/** @brief Select local assignments on a live session.
 * @ingroup hooks */
struct SessionHooks {
    /** @brief Session resolved when the operation executes. */
    SessionId session;
    /** @brief Compare owner identities without resolving their current lifetime. */
    bool operator==(const SessionHooks &) const = default;
};
/** @brief Select shared-window assignments, also inherited by its panes.
 * @ingroup hooks */
struct WindowHooks {
    /** @brief Shared window independent of its session memberships. */
    WindowId window;
    /** @brief Compare owner identities independently of session membership. */
    bool operator==(const WindowHooks &) const = default;
};
/** @brief Select local assignments on a live pane.
 * @ingroup hooks */
struct PaneHooks {
    /** @brief Pane resolved when the operation executes. */
    PaneId pane;
    /** @brief Compare owner identities without retaining their programs. */
    bool operator==(const PaneHooks &) const = default;
};
/** @brief Identify one assignment table without retaining its owner or conflating numeric entity
 * identities.
 * @ingroup hooks */
using HookOwner =
    std::variant<GlobalSessionHooks, GlobalWindowHooks, SessionHooks, WindowHooks, PaneHooks>;
} // namespace tmux_cxx
