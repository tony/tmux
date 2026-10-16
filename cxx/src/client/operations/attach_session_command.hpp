#pragma once

#include "commands/command_description.hpp"
#include "session/session_selection.hpp"
#include <tmux_cxx/client/operations/attach_client.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve stock attach-session syntax into the shared client attachment operation. */
struct AttachSessionCommand {
    /** @brief Session target resolved against current server state during execution. */
    struct Request {
        std::optional<std::string> target; ///< Exact target, or execution-time default selection.
    };
    /** @brief Declared alternate stock spellings for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"attach"};
    static constexpr std::array operations{
        AttachClient::description.id,
        ListSessions::description.id}; ///< Attachment and target query.
    /** @brief Attachment support borrowed from shared session selection. */
    static constexpr std::array<std::string_view, 2> notes{
        session_attachment_support, "attachment and session switching support only exact session "
                                    "names or $identities; other flags are unsupported"};
    /** @brief Borrowed spellings and the required client attachment operation. */
    static constexpr commands::CommandDescription description{
        .name = "attach-session",
        .syntax = "attach-session [-t target]",
        .aliases = aliases,
        .operations = operations,
        .continuation = commands::ClientContinuation::attached,
        .notes = notes};
    /** @brief Accept an omitted target or one explicit target and reject unsupported options. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Attach the invoking client and carry the session's selected membership into
     * subsequent commands. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
