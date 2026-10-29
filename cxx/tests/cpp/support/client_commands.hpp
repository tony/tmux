#pragma once

#include "client/client_command_output.hpp"
#include "client/client_command_queue.hpp"
#include "client/client_terminal_routing.hpp"
#include "server/api_catalogs.hpp"

namespace tmux_cxx::test {
/** @brief Advance an attached client's queue through current work, preserving waits and delivering
 * errors. */
inline Result<void> advance_client_commands(Server &server, ClientId client) {
    const auto queue = ClientCommandQueue::borrow(server, client);
    if (!queue)
        return std::unexpected(queue.error());
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    for (std::size_t step = 0; step < 2 * commands::command_queue_item_limit; ++step) {
        auto event = queue->get().advance_one(server, &catalog);
        if (!event)
            return {};
        if (auto delivered = ClientCommandOutput::deliver(server, client, event->outcome);
            !delivered)
            return delivered;
        if (queue->get().waiting() || queue->get().empty())
            return {};
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::backpressure, "fixture command queue did not yield"});
}

/** @brief Drive readiness and its resulting FIFO work without waiting for another descriptor event.
 */
inline ClientTerminalRouteOutcome
route_client_io(Server &server, ClientId client, short input_events, short output_events,
                TerminalKeyDecoder::Clock::time_point now = TerminalKeyDecoder::Clock::now()) {
    const auto routed =
        ClientTerminalRouting::route_ready_io(server, client, input_events, output_events, now);
    if (routed != ClientTerminalRouteOutcome::routed)
        return routed;
    return advance_client_commands(server, client) ? routed : ClientTerminalRouteOutcome::failed;
}

/** @brief Advance through successful key callbacks to the next observable command event or wait. */
inline std::optional<commands::CommandQueueEvent> next_command_event(commands::CommandQueue &queue,
                                                                     Server &server) {
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    for (std::size_t step = 0; step <= commands::command_queue_item_limit; ++step) {
        auto event = queue.advance_one(server, &catalog);
        if (!event || event->kind != commands::CommandQueueEventKind::callback || !event->outcome ||
            queue.waiting())
            return event;
    }
    return std::nullopt;
}
} // namespace tmux_cxx::test
