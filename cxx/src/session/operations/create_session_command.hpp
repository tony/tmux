#pragma once

#include "commands/command_registry.hpp"
#include "session/new_session_options.hpp"
#include <tmux_cxx/client/operations/attach_client.hpp>
#include <tmux_cxx/session/operations/create_session.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate declared stock new-session syntax into the shared CreateSession operation. */
struct CreateSessionCommand {
    using Request = NewSessionOptions; ///< Shared stock and CLI syntax, independent of native wire.
    /** @brief Declared alternate stock spellings for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"new"};
    static constexpr std::array operations{
        CreateSession::description.id, AttachClient::description.id,
        ListSessions::description.id}; ///< Creation and attached target selection requirements.
    /** @brief Borrowed spellings and required native operation identities. */
    static constexpr commands::CommandDescription description{
        "new-session",
        aliases,
        operations,
        commands::ClientContinuation::unchanged,
        commands::CommandOutput::none,
        true};
    /** @brief Accept optional name, detached creation, and one command through shared syntax. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Declare attachment from the validated request before command-group admission. */
    static commands::ClientContinuation continuation(const Request &request) noexcept;
    /** @brief Execute the same creation validation used by native clients. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
