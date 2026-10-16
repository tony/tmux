#include "configuration/server_source_files.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

#include <algorithm>

namespace tmux_cxx {
configuration::SourceFileReader &ServerSourceFiles::borrow(Server &server) noexcept {
    return server.state_->source_file_reader;
}

Result<configuration::SourceFileRead>
ServerSourceFiles::read(Server &server, const commands::CommandContext &context, std::string path) {
    if (server.state_->shutdown_attempted)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "server is shutting down"});
    const bool standard_input = path == "-";
    if (context.client) {
        const auto client = server.state_->clients.find(*context.client);
        if (client == server.state_->clients.end())
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "source-file client no longer exists"});
        const bool local = client->second->session.has_value();
        const auto &compatibility = client->second->stock_compatibility;
        if (!compatibility)
            return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                             "source-file requires an identified stock client"});
        if (standard_input &&
            (local || compatibility->mode == protocol::tmux::ConnectionMode::control))
            return std::unexpected(TmuxError{TmuxErrorCode::io, "Bad file descriptor: -"});
        if (!local)
            return borrow(server).read_client(*context.client, std::move(path), standard_input);
        if (!path.starts_with('/'))
            return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                             "attached source-file requires an absolute path"});
    }
    if (standard_input)
        return std::unexpected(TmuxError{TmuxErrorCode::io, "Bad file descriptor: -"});
    return borrow(server).read_local(std::move(path));
}
} // namespace tmux_cxx
