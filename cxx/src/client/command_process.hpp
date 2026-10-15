#pragma once

#include "client/client_process.hpp"

namespace tmux_cxx {
/** @brief Run one bounded command without terminal admission and preserve its remote exit status.
 *
 * Output delivery restores borrowed descriptor flags and process signal state on return.
 */
Result<int> run_command_process(const ClientProcessOptions &options,
                                std::span<const std::string> command);
} // namespace tmux_cxx
