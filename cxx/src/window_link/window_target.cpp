#include "window_link/window_target.hpp"

#include "commands/session_target.hpp"

#include <algorithm>
#include <charconv>
#include <limits>

namespace tmux_cxx {
Result<std::uint32_t> parse_window_index(std::string_view text) {
    std::uint32_t index = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
    if (error != std::errc{} || end != text.data() + text.size() ||
        index > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "window target requires an index in 0..2147483647"});
    }
    return index;
}
Result<SessionWindowTarget> parse_session_window_target(std::string_view target) {
    const auto separator = target.find(':');
    const auto session = target.substr(0, separator);
    if (session.empty()) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "window target requires an explicit session"});
    }
    SessionWindowTarget parsed{std::string(session), std::nullopt};
    if (separator == target.npos) {
        return parsed;
    }
    const auto index = parse_window_index(target.substr(separator + 1));
    if (!index)
        return std::unexpected(index.error());
    parsed.index = *index;
    return parsed;
}
Result<WindowLinkSnapshot> resolve_window_link_target(const Server &server,
                                                      const SessionWindowTarget &target) {
    if (!target.index) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "window target requires an explicit index"});
    }
    const auto session = commands::resolve_session_target(server, target.session);
    if (!session) {
        return std::unexpected(session.error());
    }
    return resolve_window_link_target(server, *session, *target.index);
}
Result<WindowLinkSnapshot> resolve_window_link_target(const Server &server, SessionId session,
                                                      std::uint32_t index) {
    const auto links = server.window_links(session);
    if (!links) {
        return std::unexpected(links.error());
    }
    const auto link = std::ranges::find(*links, index, &WindowLinkSnapshot::index);
    if (link == links->end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "window index no longer exists in this session"});
    }
    return *link;
}
} // namespace tmux_cxx
