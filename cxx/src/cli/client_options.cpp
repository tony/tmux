#include "cli/client_options.hpp"

namespace tmux_cxx::cli {
Result<ClientOptions> read_client_options(std::span<const std::string_view> arguments) {
    ClientOptions options;
    bool socket_selected = false;
    bool profile_selected = false;
    std::size_t index = 0;
    while (index < arguments.size() && arguments[index].starts_with('-')) {
        const auto flag = arguments[index++];
        if (flag != "--socket" && flag != "--profile")
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "unknown client option: " + std::string(flag)});
        if (index == arguments.size() || arguments[index].empty() ||
            arguments[index].starts_with("--"))
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             std::string(flag) + " requires a value"});
        const auto value = arguments[index++];
        if (flag == "--socket") {
            if (socket_selected)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "duplicate --socket option"});
            if (value.find('\0') != value.npos)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "invalid client socket path"});
            options.socket_path = value;
            socket_selected = true;
        } else {
            if (profile_selected)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "duplicate --profile option"});
            if (value == protocol::tmux::legacy_profile.name)
                options.profile = protocol::tmux::legacy_profile;
            else if (value == protocol::tmux::modern_profile.name)
                options.profile = protocol::tmux::modern_profile;
            else
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "unknown stock protocol profile: " + std::string(value)});
            profile_selected = true;
        }
    }
    if (!socket_selected)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client requires --socket PATH"});
    if (index == arguments.size())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "CLI action spelling is required"});
    options.arguments = arguments.subspan(index);
    return options;
}
} // namespace tmux_cxx::cli
