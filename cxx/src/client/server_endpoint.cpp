#include "client/server_endpoint.hpp"

#include <cstdlib>
#include <filesystem>
#include <sys/un.h>
#include <unistd.h>

namespace tmux_cxx {
Result<ServerEndpoint> resolve_server_endpoint(std::optional<std::string_view> requested) {
    ServerEndpoint endpoint;
    if (requested) {
        endpoint.socket_path = *requested;
    } else {
        const auto *configured = std::getenv("TMUX_CXX_TMPDIR");
        const std::filesystem::path base = configured ? configured : "/tmp";
        if (!base.is_absolute())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "TMUX_CXX_TMPDIR must be an absolute directory"});
        endpoint.socket_path =
            (base / ("tmux-cxx-" + std::to_string(::getuid())) / "default").string();
        endpoint.origin = ServerEndpointOrigin::default_path;
    }
    constexpr auto native_suffix_size = std::string_view(".native").size();
    if (endpoint.socket_path.empty() || endpoint.socket_path.find('\0') != std::string::npos ||
        endpoint.socket_path.size() + native_suffix_size >= sizeof(sockaddr_un::sun_path))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "server socket path cannot accommodate native endpoint"});
    return endpoint;
}
} // namespace tmux_cxx
