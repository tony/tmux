#pragma once

#include <tmux_cxx/pane/pane_output_cursor.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <vector>

namespace tmux_cxx {
class Server;
/** @brief Separate completed-program draining from publication and pane-graph retirement. */
class PaneExit {
  public:
    /** @brief Drain completed children within PTY budgets and capture final tails while retaining
     * their pane graph. */
    static Result<std::vector<PaneOutputCursor>> collect_ready(Server &server);
    /** @brief Remove one completed pane after its final tail has been copied to admitted output
     * consumers. */
    static Result<void> commit_ready(Server &server, const PaneOutputCursor &tail);
    /** @brief Report completed panes needing another drain or publication turn without descriptor
     * readiness. */
    static bool has_runnable_work(const Server &server);
    /** @brief Report whether completed-program collection owns this pane's PTY servicing. */
    static bool collecting_output(const Server &server, PaneId pane);
    /** @brief Report final-output completion while a pane remains available to admitted native
     * waiters. */
    static bool output_drained(const Server &server, PaneId pane);
};
} // namespace tmux_cxx
