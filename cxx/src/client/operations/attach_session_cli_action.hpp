#pragma once

#include "cli/action_registry.hpp"

#include <array>
#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Adapt optional session targeting to the ordinary interactive client process. */
struct AttachSessionCliAction {
    /** @brief Own the server-resolved session target before opening the stock endpoint. */
    struct Request {
        std::optional<std::string> target; ///< Omission selects a session at execution time.
    };
    static constexpr std::array<std::string_view, 1> aliases{"attach"}; ///< Short CLI spelling.
    static constexpr cli::ActionDescription description{
        "attach-session", "[-t TARGET]", aliases, false,
        ServerStartPolicy::if_absent}; ///< Canonical syntax and startup permission.
    /** @brief Decode an optional target before endpoint connection or daemon startup. */
    static Result<Request> read(std::span<const std::string_view> arguments);
    /** @brief Preserve the interactive client's remote process status and local failure result. */
    static Result<int> execute(cli::ActionInvocation &invocation, Request request);
};
} // namespace tmux_cxx
