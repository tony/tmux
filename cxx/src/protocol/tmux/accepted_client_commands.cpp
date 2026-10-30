#include "protocol/tmux/accepted_client_protocol.hpp"

#include "client/client_command_output.hpp"
#include "client/client_command_queue.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_catalog.hpp"
#include "commands/command_list.hpp"
#include "configuration/server_source_files.hpp"
#include "configuration/server_startup_configuration.hpp"
#include "protocol/tmux/accepted_client_compatibility.hpp"
#include "protocol/tmux/control/limits.hpp"
#include "protocol/tmux/payload_codec.hpp"
#include <tmux_cxx/server/server.hpp>

#include <stdexcept>
#include <utility>

namespace tmux_cxx::protocol::tmux {
namespace {
/** @brief Select the registered default only for an argument-free initial stock command. */
Result<commands::CommandList> read_startup_commands(const commands::CommandCatalog &catalog,
                                                    const TmuxProtocolProfile &profile,
                                                    std::span<const std::uint8_t> payload) {
    auto arguments = decode_command_arguments(profile, payload);
    if (!arguments)
        return std::unexpected(arguments.error());
    return arguments->empty() ? commands::CommandList::from_default(catalog)
                              : commands::CommandList::from_arguments(catalog, *arguments);
}

/** @brief Admit a prepared group or its ordered error without invoking command behavior. */
void admit_command_list(commands::CommandQueue &queue, Result<commands::CommandList> list,
                        ClientId client, commands::CommandSource source) {
    auto admitted = list ? queue.enqueue(*list, commands::CommandContext{client}, source)
                         : queue.enqueue_error(std::move(list.error()), source);
    if (!admitted) {
        throw std::length_error(admitted.error().message);
    }
}
} // namespace

AcceptedClientProtocol::StockClientAdmission *
AcceptedClientProtocol::attached_terminal_admission() {
    if (auto *attached = std::get_if<AttachedTerminalPhase>(&phase_)) {
        return &attached->admission;
    }
    if (auto *running = std::get_if<RunningCommandListPhase>(&phase_);
        running && running->attached) {
        return &running->admission;
    }
    return nullptr;
}

bool AcceptedClientProtocol::command_queue_runnable(Server &server) const {
    if (!std::holds_alternative<RunningCommandListPhase>(phase_) &&
        !std::holds_alternative<ControlModePhase>(phase_) &&
        !std::holds_alternative<AttachedTerminalPhase>(phase_)) {
        return false;
    }
    if (ServerStartupConfiguration::borrow(server).blocks(client_id_))
        return false;
    auto queue = ClientCommandQueue::borrow(server, client_id_);
    const auto detach = StockClientLifecycle::detach_requested(server, client_id_);
    return queue &&
           (queue->get().has_runnable_work() || (detach && detach_waiting_for_commands_)) &&
           !command_output_waiting();
}

std::optional<AcceptedClientProtocol::Clock::time_point>
AcceptedClientProtocol::next_command_deadline(Server &server) const {
    auto queue = ClientCommandQueue::borrow(server, client_id_);
    return queue ? queue->get().next_deadline() : std::nullopt;
}

Result<AcceptedClientProtocol::TransportAction> AcceptedClientProtocol::advance_command_queue(
    Server &server, const commands::CommandCatalog &catalog, control::CommandSequence &sequence) {
    try {
        const auto advanced = advance_commands(server, catalog, sequence);
        return TransportAction{std::exchange(outbound_bytes_, {}), closes_after_outbound(),
                               advanced};
    } catch (const std::exception &error) {
        return std::unexpected(TmuxError{TmuxErrorCode::protocol, error.what()});
    }
}

bool AcceptedClientProtocol::advance_commands(Server &server,
                                              const commands::CommandCatalog &catalog,
                                              control::CommandSequence &sequence) {
    if (!std::holds_alternative<RunningCommandListPhase>(phase_) &&
        !std::holds_alternative<ControlModePhase>(phase_) &&
        !std::holds_alternative<AttachedTerminalPhase>(phase_)) {
        return false;
    }
    if (ServerStartupConfiguration::borrow(server).blocks(client_id_))
        return false;
    if (attached_terminal_admission() && StockClientLifecycle::departure(server, client_id_))
        return false;
    deliver_startup_configuration_causes(server);
    advance_file_reads(server);
    auto queue = ClientCommandQueue::borrow(server, client_id_);
    if (!queue) {
        throw std::runtime_error(queue.error().message);
    }
    bool advanced = false;
    for (std::size_t count = 0; count < control::maximum_commands_per_turn; ++count) {
        if (queue->get().empty() || command_output_waiting()) {
            break;
        }
        std::optional<control::CommandGuard> guard;
        if (auto *control_mode = std::get_if<ControlModePhase>(&phase_);
            control_mode && queue->get().needs_command_guard()) {
            guard =
                sequence.next(control_mode->startup_complete ? control::CommandOrigin::control_input
                                                             : control::CommandOrigin::initial);
        }
        auto event = queue->get().advance_one(server, &catalog);
        advanced = advanced || event.has_value();
        // Departure owns cancellation and the exit handshake, including after this command.
        if (attached_terminal_admission() && StockClientLifecycle::departure(server, client_id_))
            return advanced;
        if (!event) {
            break;
        }
        deliver_command_event(server, catalog, std::move(*event), guard);
    }
    advance_file_reads(server);
    if (queue->get().empty()) {
        finish_command_list();
    }
    return advanced;
}

void AcceptedClientProtocol::deliver_startup_configuration_causes(Server &server) {
    auto *control_mode = std::get_if<ControlModePhase>(&phase_);
    const auto &startup = ServerStartupConfiguration::borrow(server);
    if (!control_mode || control_mode->startup_causes_reported || !startup.finished() ||
        startup.initial_client() != client_id_)
        return;
    for (const auto &cause : startup.causes()) {
        auto record = "%config-error " + cause;
        if (record.back() != '\n')
            record.push_back('\n');
        if (auto queued = control_mode->channel->queue_record(std::move(record)); !queued)
            throw std::length_error(queued.error().message);
    }
    if (startup.causes_truncated()) {
        if (auto queued = control_mode->channel->queue_record(
                "%config-error startup configuration causes truncated\n");
            !queued)
            throw std::length_error(queued.error().message);
    }
    control_mode->startup_causes_reported = true;
}

void AcceptedClientProtocol::advance_file_reads(Server &server) {
    auto frames =
        file_reads_.advance(ServerSourceFiles::borrow(server), require_selected_profile());
    if (!frames)
        throw std::runtime_error(frames.error().message);
    queue_server_frame(std::move(*frames));
}

void AcceptedClientProtocol::deliver_command_event(Server &server,
                                                   const commands::CommandCatalog &catalog,
                                                   commands::CommandQueueEvent event,
                                                   std::optional<control::CommandGuard> guard) {
    if (auto *control_mode = std::get_if<ControlModePhase>(&phase_)) {
        const bool succeeded = event.outcome.has_value();
        std::string output =
            succeeded ? std::move(event.outcome->output) : std::move(event.outcome.error().message);
        if (event.kind == commands::CommandQueueEventKind::fired) {
            if (!guard) {
                throw std::logic_error("control command fired without an allocated guard");
            }
            auto queued = control_mode->channel->queue_command_result(
                control_mode->admission.profile.control_mode, *guard,
                succeeded ? control::CommandOutcome::succeeded : control::CommandOutcome::failed,
                output);
            if (!queued) {
                throw std::length_error(queued.error().message);
            }
        } else if (!output.empty() ||
                   event.kind == commands::CommandQueueEventKind::source_file_read_error ||
                   event.kind == commands::CommandQueueEventKind::source_file_configuration_error) {
            if (event.kind == commands::CommandQueueEventKind::source_file_configuration_error)
                output.insert(0, "%config-error ");
            if (output.empty() || output.back() != '\n') {
                output.push_back('\n');
            }
            if (auto queued = control_mode->channel->queue_record(std::move(output)); !queued) {
                throw std::length_error(queued.error().message);
            }
        }
        if (event.source == commands::CommandSource::startup && event.list_finished) {
            control_mode->startup_complete = true;
        }
        return;
    }
    if (std::holds_alternative<AttachedTerminalPhase>(phase_)) {
        if (auto delivered = ClientCommandOutput::deliver(server, client_id_, event.outcome);
            !delivered)
            throw std::runtime_error(delivered.error().message);
        return;
    }
    auto *running = std::get_if<RunningCommandListPhase>(&phase_);
    if (!running) {
        throw std::logic_error("command queue result has no receiving client role");
    }
    const bool succeeded = event.outcome.has_value();
    if (!succeeded) {
        running->exit_status = 1;
    } else if (event.outcome->continuation == commands::ClientContinuation::attached &&
               !running->attached) {
        const auto previous = server.stock_client_compatibility(client_id_);
        if (!previous)
            throw std::runtime_error(previous.error().message);
        auto compatibility = assess_accepted_client_compatibility(
            running->admission.profile, ConnectionMode::interactive, catalog, key_tables_.get(),
            &*previous);
        if (auto updated =
                StockClientLifecycle::update_stock_compatibility(server, client_id_, compatibility);
            !updated) {
            throw std::runtime_error(updated.error().message);
        }
        close_command_output();
        queue_server_frame(
            encode_imsg(message_number(TmuxMessage::ready), {}, running->admission.profile));
        running->admission.compatibility = std::move(compatibility);
        running->attached = true;
    }
    if (running->attached) {
        if (auto delivered = ClientCommandOutput::deliver(server, client_id_, event.outcome);
            !delivered)
            throw std::runtime_error(delivered.error().message);
        return;
    }
    std::string output = succeeded ? std::move(event.outcome->output)
                                   : std::move(event.outcome.error().message) + "\n";
    queue_command_output(std::move(output), succeeded);
}

void AcceptedClientProtocol::invoke_client_command(Server &server,
                                                   const commands::CommandCatalog &catalog,
                                                   std::span<const std::uint8_t> payload,
                                                   control::CommandSequence &sequence) {
    if (std::holds_alternative<IdentifyingPhase>(phase_)) {
        queue_command_exit(1);
        return;
    }
    auto queue = ClientCommandQueue::borrow(server, client_id_);
    if (!queue) {
        throw std::runtime_error(queue.error().message);
    }
    if (auto *awaiting = std::get_if<AwaitingControlStartCommandPhase>(&phase_)) {
        auto admission = std::move(awaiting->admission);
        auto channel = std::move(awaiting->channel);
        auto cursor = std::move(awaiting->session_event_cursor);
        auto list = read_startup_commands(catalog, admission.profile, payload);
        admit_command_list(queue->get(), std::move(list), client_id_,
                           commands::CommandSource::startup);
        phase_.emplace<ControlModePhase>(std::move(admission), std::move(channel),
                                         control::SessionNotificationFeed{std::move(cursor)});
    } else if (auto *awaiting = std::get_if<AwaitingOneShotCommandPhase>(&phase_)) {
        auto admission = std::move(awaiting->admission);
        auto list = read_startup_commands(catalog, admission.profile, payload);
        if (list) {
            if (auto delivery = list->require_separate_printing_and_attachment(); !delivery) {
                list = std::unexpected(delivery.error());
            }
        }
        admit_command_list(queue->get(), std::move(list), client_id_,
                           commands::CommandSource::startup);
        phase_.emplace<RunningCommandListPhase>(std::move(admission));
    } else {
        throw std::invalid_argument("stock command is invalid in the current client phase");
    }
    advance_commands(server, catalog, sequence);
}

void AcceptedClientProtocol::invoke_control_command(Server &server,
                                                    const commands::CommandCatalog &catalog,
                                                    std::string_view line) {
    if (!std::holds_alternative<ControlModePhase>(phase_)) {
        throw std::logic_error("control command requires an active control client");
    }
    auto queue = ClientCommandQueue::borrow(server, client_id_);
    if (!queue) {
        throw std::runtime_error(queue.error().message);
    }
    auto list = commands::CommandList::from_control_text(catalog, line);
    if (!list) {
        list.error().message.insert(0, "parse error: ");
    }
    admit_command_list(queue->get(), std::move(list), client_id_,
                       commands::CommandSource::submitted);
}

void AcceptedClientProtocol::continue_command_output(std::span<const std::uint8_t> payload) {
    auto *running = std::get_if<RunningCommandListPhase>(&phase_);
    if (!running || running->attached) {
        throw std::invalid_argument("stock command has no file stream awaiting acknowledgement");
    }
    HostPayloadReader acknowledgement(running->admission.profile, payload);
    const auto identity = acknowledgement.read_u32();
    const auto error = acknowledgement.read_u32();
    acknowledgement.require_end();
    for (auto &stream : running->output) {
        if (stream.identity != identity ||
            stream.state != CommandOutputStream::State::awaiting_acknowledgement) {
            continue;
        }
        if (error != 0) {
            throw std::runtime_error("stock client could not open command output");
        }
        stream.state = CommandOutputStream::State::writable;
        flush_command_output(stream);
        return;
    }
    throw std::invalid_argument("invalid stock output-stream acknowledgement");
}
} // namespace tmux_cxx::protocol::tmux
