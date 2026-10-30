#pragma once

#include <tmux_cxx/pane/pane_output_cursor.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <chrono>
#include <poll.h>

namespace tmux_cxx::test {
/** @brief Collect an exact owned pane-output span while servicing input and output readiness. */
Result<std::string> read_pane_output_bytes(Server &server, PaneOutputCursor cursor,
                                           std::size_t byte_count);
/** @brief Drain an owned pane through PTY closure within 500 milliseconds, independently of child
 * exit. */
bool await_pane_pty_close(Server &server, PaneId pane);
/** @brief Advance an owned pane through readiness until its retained output contains text. */
inline bool await_pane_output(Server &server, PaneId pane, std::string_view text) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(500);
    const auto descriptors = server.pane_pty_descriptors();
    const auto descriptor = std::ranges::find(descriptors, pane, &std::pair<PaneId, int>::first);
    if (descriptor == descriptors.end())
        return false;
    while (Clock::now() < deadline) {
        server.advance_pane_pty_io(pane);
        const auto output = server.read_pane_output(pane);
        if (output && output->find(text) != std::string::npos)
            return true;
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        pollfd readiness{descriptor->second, POLLIN, 0};
        if (::poll(&readiness, 1, static_cast<int>(std::max<std::int64_t>(0, remaining))) <= 0 ||
            (readiness.revents & (POLLERR | POLLNVAL)) != 0)
            return false;
    }
    return false;
}
} // namespace tmux_cxx::test
