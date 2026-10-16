#pragma once

#include "commands/command_description.hpp"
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
    /** @brief Naming and attachment defaults shared with session creation. */
    static constexpr std::array<std::string_view, 2> notes{
        session_name_support, "new-session uses the next numeric name when omitted and attaches "
                              "unless detached; other flags are unsupported"};
    /** @brief Borrowed spellings and required native operation identities. */
    static constexpr commands::CommandDescription description{.name = "new-session",
                                                              .syntax = NewSessionOptions::syntax,
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .default_command = true,
                                                              .notes = notes};
    /** @brief Accept optional name, detached creation, and one command through shared syntax. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Declare attachment from the validated request before command-group admission. */
    static commands::ClientContinuation continuation(const Request &request) noexcept;
    /** @brief Execute the same creation validation used by native clients. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
