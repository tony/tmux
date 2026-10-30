#include "pane_output.hpp"

#include "pane/pane_output_reader.hpp"

namespace tmux_cxx::test {
Result<std::string> read_pane_output_bytes(Server &server, PaneOutputCursor cursor,
                                           std::size_t byte_count) {
    const auto descriptors = server.pane_pty_descriptors();
    const auto descriptor =
        std::ranges::find(descriptors, cursor.pane, &std::pair<PaneId, int>::first);
    if (descriptor == descriptors.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "missing test pane"});
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    std::string bytes;
    while (std::chrono::steady_clock::now() < deadline) {
        server.advance_pane_pty_io(cursor.pane);
        auto chunk = PaneOutputReader::read(server, cursor);
        if (!chunk)
            return std::unexpected(chunk.error());
        bytes += chunk->bytes;
        cursor = std::move(chunk->next);
        if (bytes.size() >= byte_count)
            return bytes;
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
                                   deadline - std::chrono::steady_clock::now())
                                   .count();
        const auto events =
            static_cast<short>(POLLIN | (server.pane_pty_write_pending(cursor.pane) ? POLLOUT : 0));
        pollfd readiness{descriptor->second, events, 0};
        if (::poll(&readiness, 1, static_cast<int>(std::max<std::int64_t>(0, remaining))) <= 0 ||
            (readiness.revents & (POLLERR | POLLNVAL)) != 0)
            break;
    }
    return std::unexpected(TmuxError{TmuxErrorCode::timeout, "pane output did not arrive"});
}
} // namespace tmux_cxx::test
