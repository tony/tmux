#pragma once

#include "commands/command.hpp"

namespace tmux_cxx {
/** @brief Deliver attached command results through client status and the selected pane view. */
class ClientCommandOutput {
  public:
    /** @brief Print into the current pane or retain a recoverable error without writing program
     * input. */
    static Result<void> deliver(Server &server, ClientId client,
                                const Result<commands::CommandOutcome> &result);
};
} // namespace tmux_cxx
