#pragma once

#include "commands/command_context.hpp"
#include "configuration/source_file_reader.hpp"

namespace tmux_cxx {
class Server;
/** @brief Route configuration acquisition through server-owned resources and the invoking client's
 * file policy. */
class ServerSourceFiles {
  public:
    /** @brief Borrow the server's reader for one daemon or protocol readiness turn. */
    static configuration::SourceFileReader &borrow(Server &server) noexcept;
    /** @brief Start client-mediated or server-local acquisition without retaining live entity
     * pointers. */
    static Result<configuration::SourceFileRead>
    read(Server &server, const commands::CommandContext &context, std::string path);
};
} // namespace tmux_cxx
