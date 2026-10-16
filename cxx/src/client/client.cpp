#include "client/client.hpp"

#include "commands/command_queue.hpp"

namespace tmux_cxx {
Client::Client(ClientId identity, std::uint64_t admitted_revision)
    : id(identity), revision(admitted_revision),
      command_queue_(std::make_unique<commands::CommandQueue>()) {}

Client::~Client() = default;

} // namespace tmux_cxx
