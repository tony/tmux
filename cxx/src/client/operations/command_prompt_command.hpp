#pragma once

#include "client/operations/open_client_prompt.hpp"
#include "commands/command_description.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Submit an ordinary client's default prompt through its originating command queue. */
struct CommandPromptCommand {
    /** @brief Request the default prompt without templates or client-selection flags. */
    struct Request {};
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No upstream alias.
    static constexpr std::array actions{OpenClientPrompt::description.id};
    ///< Typed client-local prerequisite, independent of native wire operations.
    static constexpr std::array<std::string_view, 3> notes{
        "command-prompt accepts no flags or templates; it opens the default colon editor",
        "accepted commands retain input until their queue root finishes; parse errors preserve "
        "the caller's remaining commands",
        "prompt parse errors display on the editing terminal at continuation resumption; "
        "the originating command completes normally"}; ///< Supported syntax and queue ownership.
    static constexpr commands::CommandDescription description{
        .name = "command-prompt",
        .syntax = "command-prompt",
        .aliases = aliases,
        .operations = {},
        .notes = notes,
        .client_actions = actions}; ///< Canonical command and honest action dependencies.
    /** @brief Reject every unsupported flag or template before opening an editor. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Suspend on an owned edit, then insert accepted commands under the same root. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request);
};
} // namespace tmux_cxx
