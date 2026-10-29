#pragma once

#include <tmux_cxx/server/server.hpp>

#include <optional>

namespace tmux_cxx {
namespace commands {
struct CommandInvocation;
}
/** @brief Retain a textual session target and optional window index until command execution. */
struct SessionWindowTarget {
    std::string session; ///< Exact session name or dollar-prefixed identity.
    std::optional<std::uint32_t>
        index; ///< Explicit index, absent when creation chooses a free one.
};
/** @brief Accept one decimal window index in tmux's nonnegative signed-integer range. */
Result<std::uint32_t> parse_window_index(std::string_view text);
/** @brief Parse session[:index], rejecting malformed or out-of-range indices without resolving
 * entities. */
Result<SessionWindowTarget> parse_session_window_target(std::string_view target);
/** @brief Resolve an exact indexed membership against the current server graph. */
Result<WindowLinkSnapshot> resolve_window_link_target(const Server &server,
                                                      const SessionWindowTarget &target);
/** @brief Resolve one indexed membership in an already selected live session. */
Result<WindowLinkSnapshot> resolve_window_link_target(const Server &server, SessionId session,
                                                      std::uint32_t index);
/** @brief Resolve an explicit membership or the live command default without changing caller
 * context.
 * @details A stale invoking client fails before either lookup. */
Result<WindowLinkSnapshot>
resolve_window_link_target(commands::CommandInvocation &invocation,
                           const std::optional<SessionWindowTarget> &target);
} // namespace tmux_cxx
