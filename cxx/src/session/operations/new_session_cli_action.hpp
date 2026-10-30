#pragma once

#include "cli/action_registry.hpp"

#include <array>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Adapt validated session creation to detached commands or an ordinary terminal client. */
struct NewSessionCliAction {
    /** @brief Own validated creation arguments without rewriting hook-visible input. */
    struct Request {
        std::vector<std::string>
            command;   ///< Canonical command followed by unchanged CLI arguments.
        bool detached; ///< Select command mode without consuming terminal input.
    };
    static constexpr std::array<std::string_view, 1> aliases{"new"}; ///< Short CLI spelling.
    static constexpr cli::ActionDescription description{
        "new-session", "[-d] [-s NAME] [COMMAND]", aliases, true,
        ServerStartPolicy::if_absent}; ///< Registered default and launch authorization.
    /** @brief Validate new-session operands without connecting or starting the daemon. */
    static Result<Request> read(std::span<const std::string_view> arguments);
    /** @brief Preserve detached or attached server status through the selected process role. */
    static Result<int> execute(cli::ActionInvocation &invocation, Request request);
};
} // namespace tmux_cxx
