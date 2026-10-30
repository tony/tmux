#pragma once

#include <tmux_cxx/identity.hpp>

namespace tmux_cxx {
/** @brief Carry the session, membership, window, and pane selected for terminal input or an
 * injected mode key. */
struct ClientSelection {
    SessionId session;        ///< Session owning the resolved membership.
    WindowLinkId window_link; ///< Selected membership owned by that session.
    WindowId window;          ///< Shared window reached through the selected membership.
    PaneId pane;              ///< Input target, independently of the window's active pane.
};
} // namespace tmux_cxx
