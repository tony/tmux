#include "client/client_terminal_routing.hpp"

#include "client/client.hpp"
#include "client/client_command_queue.hpp"
#include "server/state.hpp"

#include <poll.h>

namespace tmux_cxx {
namespace {
constexpr short route_failure = POLLERR | POLLHUP | POLLNVAL; ///< Terminal route closure events.
}

std::vector<ClientTerminalRoute> ClientTerminalRouting::capture(const Server &server) {
    std::vector<ClientTerminalRoute> routes;
    for (const auto &[client_id, client] : server.state_->clients) {
        if (client->session && !client->detach_requested_from && client->terminal &&
            client->terminal->active()) {
            const auto queue = ClientCommandQueue::borrow(server, client_id);
            routes.push_back({client_id, client->terminal->input_descriptor(),
                              client->terminal->output_descriptor(),
                              client->key_input.read_capacity() != 0,
                              client->terminal->output_pending(),
                              client->key_input.routing_deferred(client->status.has_prompt()) ||
                                  (!client->status.has_prompt() && queue &&
                                   client->key_input.admission_ready(queue->get())),
                              client->key_input.next_key_deadline(client->status.has_prompt())});
        }
    }
    return routes;
}

ClientTerminalRouteOutcome
ClientTerminalRouting::route_ready_io(Server &server, ClientId client_id, short input_events,
                                      short output_events,
                                      TerminalKeyDecoder::Clock::time_point now) {
    const auto client_entry = server.state_->clients.find(client_id);
    if (client_entry == server.state_->clients.end() || !client_entry->second->session ||
        client_entry->second->detach_requested_from || !client_entry->second->terminal ||
        !client_entry->second->terminal->active()) {
        return ClientTerminalRouteOutcome::superseded;
    }
    if ((input_events & route_failure) != 0 || (output_events & route_failure) != 0) {
        return ClientTerminalRouteOutcome::failed;
    }
    auto &client = *client_entry->second;
    client.key_input.begin_routing_turn();
    if ((input_events & POLLIN) != 0) {
        auto terminal_input = client.terminal->read_input(client.key_input.read_capacity());
        if (!terminal_input || terminal_input->closed) {
            return ClientTerminalRouteOutcome::failed;
        }
        if (auto appended = client.key_input.append(terminal_input->bytes); !appended) {
            return ClientTerminalRouteOutcome::failed;
        }
    }
    auto outcome = ClientTerminalRouteOutcome::routed;
    if (client.status.has_prompt()) {
        if (auto edited = client.key_input.edit_prompt(server, client_id, now); !edited) {
            if (!client.status.show_error(edited.error()))
                return ClientTerminalRouteOutcome::failed;
            outcome = ClientTerminalRouteOutcome::action_failed;
        }
    } else if (auto admitted = client.key_input.admit_keys(server, client_id, now); !admitted) {
        return ClientTerminalRouteOutcome::failed;
    }
    if ((output_events & POLLOUT) != 0) {
        std::size_t remaining_output_budget = 65536;
        if (!client.terminal->flush_output(remaining_output_budget)) {
            return ClientTerminalRouteOutcome::failed;
        }
    }
    return outcome;
}
} // namespace tmux_cxx
