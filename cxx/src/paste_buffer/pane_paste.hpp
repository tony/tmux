#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
class Server;

/** @brief Own one bounded paste and its original destination through pane input backpressure. */
class PanePaste {
  public:
    /** @brief Capture a named or newest automatic buffer, converting line feeds once without
     * admitting input. */
    static Result<PanePaste> prepare(Server &server, PaneId pane,
                                     std::optional<std::string_view> name);
    /** @brief Transfer the selected paste and disarm its previous owner. */
    PanePaste(PanePaste &&other) noexcept;
    /** @brief Prevent duplicate ownership of an unadmitted paste. */
    PanePaste(const PanePaste &) = delete;
    /** @brief Prevent replacing an unadmitted paste through assignment. */
    PanePaste &operator=(PanePaste &&) = delete;
    /** @brief Prevent assigning duplicate paste ownership. */
    PanePaste &operator=(const PanePaste &) = delete;
    /** @brief Admit the captured bytes once; backpressure preserves them, while closed or missing
     * destinations fail.
     *
     * Completion means queue admission, not PTY delivery; another server is
     * rejected. */
    Result<void> admit(Server &server);

  private:
    /** @brief Adopt bytes bounded by the paste store and retain their server-qualified destination.
     */
    PanePaste(std::string server_instance, PaneId pane, std::string bytes);
    std::string server_instance_; ///< Server identity captured with the buffer selection.
    PaneId pane_;                 ///< Original destination, cleared after transfer or admission.
    std::string bytes_;           ///< At most one paste-buffer limit of converted program input.
};
} // namespace tmux_cxx
