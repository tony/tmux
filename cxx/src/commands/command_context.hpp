#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <memory>
#include <optional>

namespace tmux_cxx {
class Server;
struct HookInvocation;
namespace commands {
/** @brief Retain a session-qualified window membership and pane without borrowing live entities. */
struct CommandTarget {
    SessionId session;        ///< Session owning this exact window membership.
    WindowLinkId window_link; ///< Session-local membership reaching the shared window.
    WindowId window;          ///< Shared window containing the target pane.
    PaneId pane;              ///< Pane selected by this context, independently of entity selection.
};

/** @brief Select hook assignments independently of the body's default command target. */
struct AfterHookTargets {
    CommandTarget lookup; ///< Live relationship selecting the hook's session owner.
    std::optional<CommandTarget>
        current; ///< Initial hook default; absence uses normal target resolution.
};

/** @brief Own one admission's invoking client and default target across commands and suspension. */
struct CommandContext {
    std::optional<ClientId> client =
        std::nullopt; ///< Absent for server-owned work; never a fake client.
    std::optional<CommandTarget> current =
        std::nullopt;          ///< Candidate default target revalidated when used.
    unsigned source_depth = 0; ///< Sourced-file ancestry; bounded independently of queue ownership.
    std::shared_ptr<const HookInvocation>
        hook{}; ///< Captured hook facts shared by this admission's descendants.
};
/** @brief Revalidate the exact session, membership, window, and pane relationship of a queued
 * target.
 */
Result<bool> command_target_is_live(const Server &server, const CommandTarget &target);
/** @brief Observe the invoking client's attachment, rejecting a stale identity even with an
 * explicit target. */
Result<std::optional<SessionId>> invoking_client_session(Server &server,
                                                         std::optional<ClientId> client);
/** @brief Preserve a live queued target, otherwise select attachment then session activity.
 * @details Validates the invoking client first and never changes the caller's context. */
Result<CommandTarget> resolve_default_command_target(Server &server, const CommandContext &context);
/** @brief Resolve an untargeted command's client attachment or recent session independently of
 * queued defaults. */
Result<CommandTarget> resolve_client_command_target(Server &server, const CommandContext &context);
} // namespace commands
} // namespace tmux_cxx
