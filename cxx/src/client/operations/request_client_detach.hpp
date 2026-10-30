#pragma once

#include "client/client_action.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx {
class Server;
/** @brief Request stock departure while retaining attachment for already admitted commands. */
struct RequestClientDetach {
    /** @brief Identify one attached stock connection without borrowing its live state. */
    struct Request {
        ClientId client; ///< Attached client whose connection will complete the departure.
    };
    using Response = void; ///< Acceptance does not imply terminal restoration or peer receipt.
    static constexpr ClientActionDescription description{{"client.request_detach"},
                                                         ClientActionEffect::departure};
    ///< Deferred connection lifecycle, independent of immediate native detachment.
    /** @brief Retain the first departing session name; repeated requests preserve the same intent.
     */
    static Result<Response> execute(Server &server, Request request);
};
} // namespace tmux_cxx
