#pragma once

#include "cli/action_registry.hpp"

#include <string>

namespace tmux_cxx {
/** @brief Adapt an explicit attach target to the ordinary interactive client process. */
struct AttachSessionCliAction {
    /** @brief Own the server-resolved session target before opening the stock endpoint. */
    struct Request {
        std::string target; ///< Session name or identity interpreted by the selected server.
    };
    static constexpr cli::ActionDescription description{"attach", "-t TARGET"}; ///< CLI syntax.
    /** @brief Require one explicit target without adding defaults or starting a daemon. */
    static Result<Request> read(std::span<const std::string_view> arguments);
    /** @brief Preserve the interactive client's remote process status and local failure result. */
    static Result<int> execute(cli::ActionInvocation &invocation, Request request);
};
} // namespace tmux_cxx
