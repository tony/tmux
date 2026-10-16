#pragma once

#include "commands/command_context.hpp"
#include "hook/hook_description.hpp"

#include <string>
#include <variant>

namespace tmux_cxx {
namespace commands {
struct CommandInvocation;
}
/** @brief Preserve session facts independently of its later name or continued existence. */
struct SessionHookSubject {
    SessionId id;     ///< Session whose committed change produced the event.
    std::string name; ///< Name captured at that change.
};
/** @brief Preserve shared-window facts independently of its memberships and later name. */
struct WindowHookSubject {
    WindowId id;      ///< Shared window whose state changed.
    std::string name; ///< Window name at the committed change.
};
/** @brief Preserve a pane identity and its shared window's event-time facts. */
struct PaneHookSubject {
    PaneId id;                ///< Pane whose mode changed.
    WindowHookSubject window; ///< Shared window captured without borrowing its lifetime.
};
/** @brief Retain committed subject facts while deferring target and assignment selection. */
struct HookEvent {
    HookDescription description; ///< Entity declaration backed by static catalog names.
    std::variant<SessionHookSubject, WindowHookSubject, PaneHookSubject> subject;
    ///< Captured facts remain distinct from the live execution target.
    std::optional<commands::CommandTarget> target; ///< Candidate revalidated at delivery.
    /** @brief Count retained event text, including terminators, for command-queue admission. */
    std::size_t text_bytes() const noexcept;
    /** @brief Select live assignments and insert their members with one independent hook context.
     * @pre The invocation belongs to this event's server-queue item.
     */
    Result<void> deliver(commands::CommandInvocation &invocation) const;
};
} // namespace tmux_cxx
