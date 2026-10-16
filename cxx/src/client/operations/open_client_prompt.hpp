#pragma once

#include "client/client_action.hpp"
#include "client/prompt_edit.hpp"
#include "commands/command_completion.hpp"

namespace tmux_cxx {
class Server;
/** @brief Open an ordinary client's editor under its exact queued command completion root. */
struct OpenClientPrompt {
    /** @brief Retain the selected client and target values without borrowing live entities. */
    struct Request {
        ClientId client;                  ///< Ordinary terminal receiving the editor.
        commands::CommandContext context; ///< Copied targets revalidated by submitted commands.
        commands::CommandCompletion completion; ///< Root retaining input until descendants retire.
    };
    using Response = std::optional<PromptEdit>; ///< Empty success preserves an existing editor.
    static constexpr ClientActionDescription description{{"client.open_prompt"},
                                                         ClientActionEffect::prompt};
    ///< Client-local ownership and effect, independent of native protocol exposure.
    /** @brief Validate attachment and command ownership before opening; competing roots report
     * backpressure. */
    static Result<Response> execute(Server &server, Request request);
};
} // namespace tmux_cxx
