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
    /** @brief Retain failed hook work without changing startup or primary-operation completion. */
    static void observe(Server &server, const commands::CommandQueueEvent &event);
    /** @brief Borrow bounded hook failures while the server remains alive. */
    static const HookDiagnostics &diagnostics(const Server &server) noexcept;
};
} // namespace tmux_cxx
