#pragma once

#include "hook/hook_diagnostics.hpp"

namespace tmux_cxx {
class Server;
namespace commands {
struct CommandQueueEvent;
}
/** @brief Capture committed entity events and retain failures on their owning server. */
class ServerHookEvents {
  public:
    /** @brief Queue copied session facts independently of the command that committed them. */
    static void record(Server &server, const HookDescription &description, SessionId session,
                       std::string name);
    /** @brief Capture a shared window through the most recently active session containing it. */
    static void record(Server &server, const HookDescription &description, WindowId window);
    /** @brief Capture a pane through its shared window while retaining that pane as the target. */
    static void record(Server &server, const HookDescription &description, PaneId pane);
    /** @brief Retain failed hook work without changing startup or primary-operation completion. */
    static void observe(Server &server, const commands::CommandQueueEvent &event);
    /** @brief Borrow bounded hook failures while the server remains alive. */
    static const HookDiagnostics &diagnostics(const Server &server) noexcept;

  private:
    /** @brief Prefer the selected membership of a window, otherwise its lowest index in the chosen
     * session. */
    static std::optional<commands::CommandTarget> window_target(const Server &server,
                                                                WindowId window);
    /** @brief Admit committed facts or retain their bounded post-mutation failure. */
    static void enqueue(Server &server, HookEvent event);
};
} // namespace tmux_cxx
