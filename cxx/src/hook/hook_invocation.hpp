#pragma once

#include "commands/command_arguments.hpp"
#include "commands/command_context.hpp"
#include "hook/hook_description.hpp"

#include <string>
#include <variant>
#include <vector>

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
/** @brief Retain command arguments independently of parser storage, suspension, and entity changes.
 */
struct CommandHookSubject {
    std::string name; ///< Canonical command spelling, independent of aliases.
    std::shared_ptr<const commands::CommandArguments> arguments;
    ///< Non-null parsed arguments shared immutably with the triggering command.
};
/** @brief Mark explicit firing, which supplies no entity-event or command-argument facts. */
struct ExplicitHookSubject {};
/** @brief Own a hook's triggering facts independently of its selected execution context. */
struct HookInvocation {
    HookDescription description; ///< Declaration backed by static catalog names.
    std::variant<SessionHookSubject, WindowHookSubject, PaneHookSubject, CommandHookSubject,
                 ExplicitHookSubject>
        subject;
    ///< Entity events, command arguments, and explicit firing remain distinct alternatives.
    std::optional<commands::CommandTarget> target; ///< Target captured at the triggering boundary.
    /** @brief Count retained hook text, including terminators, for bounded admission. */
    std::size_t text_bytes() const noexcept;
};

/** @brief Select effective hook bodies and insert them with independent context and retained facts.
 * @pre The non-null facts retain a declaration valid for this server.
 */
Result<void> insert_hook_commands(commands::CommandInvocation &invocation,
                                  std::shared_ptr<const HookInvocation> hook,
                                  std::optional<commands::CommandTarget> lookup_target,
                                  std::optional<commands::CommandTarget> current_target);
} // namespace tmux_cxx
