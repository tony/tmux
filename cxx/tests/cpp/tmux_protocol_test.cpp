#include "client/client_command_queue.hpp"
#include "client/operations/attach_session_command.hpp"
#include "client/operations/request_client_detach.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "key_table/key_binding_registry.hpp"
#include "protocol/native/framing.hpp"
#include "protocol/tmux/accepted_client_compatibility.hpp"
#include "protocol/tmux/accepted_client_protocol.hpp"
#include "protocol/tmux/control/limits.hpp"
#include "protocol/tmux/imsg_codec.hpp"
#include "protocol/tmux/payload_codec.hpp"
#include "protocol/tmux/stock_command_exchange.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/protocol/tmux/stock_profile_detector.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace tmux_cxx::protocol::tmux {
namespace {
/** @brief Exercise support discovery without adding a production command or name branch. */
struct SupportProbeCommand {
    struct Request {}; ///< Argument-free session observation.
    static constexpr std::array<std::string_view, 1> aliases{"support-alias"};
    ///< Alternate spelling sharing the fixture's canonical identity.
    static constexpr std::array operations{ListSessions::description.id};
    ///< Actual query dependency admitted by the production operation catalog.
    static constexpr std::array<std::string_view, 1> notes{"support-probe observes sessions"};
    ///< Distinctive support fact shared with the fixture's key binding.
    static constexpr commands::CommandDescription description{
        "support-probe",
        "support-probe",
        aliases,
        operations,
        commands::ClientContinuation::unchanged,
        commands::CommandOutput::none,
        false,
        notes};
    ///< Static descriptor borrowed through the isolated catalog's lifetime.
    /** @brief Accept only the fixture's declared argument-free syntax. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "unexpected argument"});
        return Request{};
    }
    /** @brief Invoke the declared session observation without printing command output. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request) {
        auto sessions = ListSessions::execute(invocation.server, {});
        if (!sessions)
            return std::unexpected(sessions.error());
        return commands::CommandOutcome{{}, commands::ClientContinuation::unchanged};
    }
};

/** @brief Supply command-backed keys whose support declarations central policy cannot know. */
template <key_table::KeyCode Key> struct SupportProbeBinding {
    static constexpr std::array<std::string_view, 2> notes{SupportProbeCommand::notes.front(),
                                                           "support-probe key observes sessions"};
    ///< Shared command fact and key-only fact used to prove report deduplication.
    static constexpr key_table::KeyBindingDescription description{
        "prefix", Key, "support-probe", {}, notes};
    ///< Unfamiliar normalized key whose identity must survive frozen discovery.
};
} // namespace

/** @brief Every complete accepted-client report fits the existing native codec without losing
 * command or key discovery. */
TEST(TmuxProtocol, AcceptedFullCatalogFitsNativeReport) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const auto mode :
             {ConnectionMode::command, ConnectionMode::control, ConnectionMode::interactive}) {
            SCOPED_TRACE(profile.name);
            SCOPED_TRACE(static_cast<int>(mode));
            const auto report = assess_accepted_client_compatibility(
                profile, mode, catalogs->stock_commands, catalogs->default_key_bindings);
            SCOPED_TRACE(report.limitations.size());
            native::NativePayloadWriter writer;
            ASSERT_NO_THROW(writer.stock_compatibility(report));
            EXPECT_LE(writer.bytes.size(), native::max_payload);
            native::NativePayloadReader reader(writer.bytes);
            const auto decoded = reader.stock_compatibility();
            EXPECT_TRUE(reader.finished());
            EXPECT_EQ(decoded.commands, report.commands);
            EXPECT_EQ(decoded.limitations, report.limitations);
            std::string notes;
            for (const auto &note : decoded.limitations)
                notes += note + '\n';
            for (const auto &command : catalogs->stock_commands.descriptions())
                EXPECT_NE(notes.find("supported syntax: " + std::string(command.syntax) + '\n'),
                          std::string::npos)
                    << command.name;
            if (mode == ConnectionMode::interactive) {
                EXPECT_NE(notes.find("key prefix %: split-window -h"), std::string::npos);
                EXPECT_NE(notes.find("key copy-mode Left: send-keys -X cursor-left"),
                          std::string::npos);
                EXPECT_NE(notes.find("key copy-mode Right: send-keys -X cursor-right"),
                          std::string::npos);
            }
        }
    }
}

/** @brief Discover only registered canonical support and interactive keys, including aliases and
 * unfamiliar identities. */
TEST(TmuxProtocol, AcceptedCompatibilityUsesFrozenEntityDescriptions) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<SupportProbeCommand>());
    const auto command_catalog = std::move(commands).freeze(catalogs->native_operations);
    ASSERT_TRUE(command_catalog);
    key_table::KeyBindingRegistry keys;
    ASSERT_TRUE((keys.add<SupportProbeBinding<key_table::KeyCode{'v'}>>()));
    ASSERT_TRUE((keys.add<SupportProbeBinding<key_table::KeyCode{
                     key_table::home_key.value, key_table::KeyModifier::meta_control}>>()));
    ASSERT_TRUE((keys.add<SupportProbeBinding<key_table::KeyCode{
                     0x110100, static_cast<key_table::KeyModifier>(0x80)}>>()));
    const auto key_catalog = std::move(keys).freeze(*command_catalog);
    ASSERT_TRUE(key_catalog);
    for (const auto mode :
         {ConnectionMode::command, ConnectionMode::control, ConnectionMode::interactive}) {
        SCOPED_TRACE(static_cast<int>(mode));
        const auto report = assess_accepted_client_compatibility(modern_profile, mode,
                                                                 *command_catalog, *key_catalog);
        EXPECT_EQ(report.direction, ProtocolDirection::stock_client_to_cxx_server);
        EXPECT_EQ(report.commands, (std::vector<std::string>{"support-alias", "support-probe"}));
        EXPECT_EQ(std::ranges::count(report.limitations, "supported syntax: support-probe"), 1);
        EXPECT_EQ(std::ranges::count(report.limitations, SupportProbeCommand::notes.front()), 1);
        EXPECT_EQ(std::ranges::count(report.limitations, "support-probe key observes sessions"),
                  mode == ConnectionMode::interactive ? 1 : 0);
        for (const auto key : {"v", "C-M-Home", "Key(0x110100,modifiers=0x80)"}) {
            const auto binding = "key prefix " + std::string(key) + ": support-probe";
            /** @brief Match a complete key description inside its bounded report group. */
            const auto matches_binding = [&binding](const std::string &note) {
                return note.find(binding) != std::string::npos;
            };
            EXPECT_EQ(std::ranges::count_if(report.limitations, matches_binding),
                      mode == ConnectionMode::interactive ? 1 : 0);
        }
        for (const auto &limitation : report.limitations) {
            EXPECT_EQ(limitation.find("new-window"), std::string::npos);
            EXPECT_EQ(limitation.find("paste-buffer"), std::string::npos);
            EXPECT_EQ(limitation.find("the prefix table contains"), std::string::npos);
        }
    }
    const auto reverse = TmuxCompatibilityPolicy{}.assess_stock_server(modern_profile, "3.7",
                                                                       ConnectionMode::interactive);
    EXPECT_TRUE(reverse.commands.empty());
    for (const auto &limitation : reverse.limitations)
        EXPECT_EQ(limitation.find("support-probe"), std::string::npos);
}

/** @brief Identification and ordinary attachment retain lifecycle-activated quirks while using
 * the supplied catalogs. */
TEST(TmuxProtocol, AttachmentReassemblesCatalogSupportAndRetainsDynamicQuirks) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<SupportProbeCommand>());
    ASSERT_TRUE(commands.add<AttachSessionCommand>());
    const auto command_catalog = std::move(commands).freeze(catalogs->native_operations);
    ASSERT_TRUE(command_catalog);
    key_table::KeyBindingRegistry keys;
    ASSERT_TRUE((keys.add<SupportProbeBinding<key_table::KeyCode{'v'}>>()));
    const auto key_catalog = std::move(keys).freeze(*command_catalog);
    ASSERT_TRUE(key_catalog);
    for (const auto &profile : {legacy_profile, modern_profile}) {
        SCOPED_TRACE(profile.name);
        int master = -1, slave = -1;
        winsize dimensions{};
        ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, &dimensions), 0);
        posix::OwnedFd master_owner(master), slave_owner(slave);
        Server server;
        const auto session = server.create_session("catalog-support", "/bin/cat");
        ASSERT_TRUE(session);
        const auto client = StockClientLifecycle::accept(server);
        ASSERT_TRUE(client);
        StockClientIdentification identification;
        identification.terminal_type = "xterm-256color";
        identification.process_id = static_cast<std::uint32_t>(::getpid());
        StockCommandExchange exchange(profile);
        const std::vector<std::string> arguments{"attach", "-t", "catalog-support"};
        const auto frames = exchange.begin_command(identification, arguments);
        ASSERT_TRUE(frames);
        ASSERT_FALSE(frames->empty());
        AcceptedClientProtocol protocol(*client, *key_catalog);
        control::CommandSequence sequence;
        for (const auto &frame : std::span(*frames).first(frames->size() - 1)) {
            std::vector<posix::OwnedFd> transferred;
            if (frame.descriptor != StockClientDescriptor::none)
                transferred.emplace_back(::dup(slave));
            ASSERT_TRUE(protocol.receive_client_traffic(frame.bytes, std::move(transferred), server,
                                                        *command_catalog, sequence));
        }
        const auto identified = server.stock_client_compatibility(*client);
        ASSERT_TRUE(identified);
        EXPECT_EQ(identified->mode, ConnectionMode::command);
        EXPECT_EQ(identified->commands, command_catalog->spellings());
        EXPECT_TRUE(
            std::ranges::contains(identified->limitations, SupportProbeCommand::notes.front()));
        const auto quirk = protocol_quirk(ProtocolQuirk::zero_terminal_dimensions_use_defaults);
        ASSERT_TRUE(std::ranges::contains(identified->quirks, quirk.name));
        auto active = *identified;
        ASSERT_TRUE(activate_protocol_quirk(
            active, ProtocolQuirk::first_identified_client_starts_configuration));
        ASSERT_TRUE(StockClientLifecycle::update_stock_compatibility(server, *client, active));
        const auto command_header = decode_imsg_header(frames->back().bytes);
        ASSERT_TRUE(command_header);
        ASSERT_EQ(command_header->type, message_number(TmuxMessage::command));
        ASSERT_TRUE(protocol.receive_client_traffic(frames->back().bytes, {}, server,
                                                    *command_catalog, sequence));
        ASSERT_EQ(server.clients().front().session, session->id);
        const auto attached = server.stock_client_compatibility(*client);
        ASSERT_TRUE(attached);
        EXPECT_EQ(attached->mode, ConnectionMode::interactive);
        EXPECT_EQ(attached->commands, command_catalog->spellings());
        EXPECT_EQ(std::ranges::count(attached->quirks, quirk.name), 1);
        EXPECT_EQ(std::ranges::count(attached->limitations, quirk.consequence), 1);
        EXPECT_TRUE(std::ranges::contains(
            attached->quirks,
            protocol_quirk(ProtocolQuirk::first_identified_client_starts_configuration).name));
        EXPECT_EQ(std::ranges::count(attached->limitations, SupportProbeCommand::notes.front()), 1);
        EXPECT_TRUE(std::ranges::contains(attached->limitations, "key prefix v: support-probe"));
    }
}

/** @brief Restore terminals before EXIT or DETACH, drain ready detach tails across turns, and
 * cancel waiting work at departure.
 */
TEST(TmuxProtocol, SessionDepartureSelectsExitWithoutChangingExplicitDetach) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const int departure_kind : {0, 1, 2, 3}) {
            const bool destroy_session = departure_kind == 1 || departure_kind == 3;
            SCOPED_TRACE(profile.name);
            SCOPED_TRACE(departure_kind);
            int master = -1, slave = -1;
            ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
            posix::OwnedFd master_owner(master), slave_owner(slave);
            termios original{};
            ASSERT_EQ(::tcgetattr(slave, &original), 0);
            const auto original_flags = ::fcntl(slave, F_GETFL);
            ASSERT_GE(original_flags, 0);
            Server server;
            const auto session = server.create_session("departure", "/bin/cat");
            ASSERT_TRUE(session);
            const auto client = StockClientLifecycle::accept(server);
            ASSERT_TRUE(client);
            StockClientIdentification identification;
            identification.terminal_type = "xterm-256color";
            identification.process_id = static_cast<std::uint32_t>(::getpid());
            StockCommandExchange exchange(profile);
            const std::vector<std::string> arguments{"attach-session", "-t", "departure"};
            const auto frames = exchange.begin_command(identification, arguments);
            ASSERT_TRUE(frames);
            AcceptedClientProtocol protocol(*client, catalogs->default_key_bindings);
            control::CommandSequence sequence;
            for (const auto &frame : *frames) {
                std::vector<posix::OwnedFd> transferred;
                if (frame.descriptor != StockClientDescriptor::none)
                    transferred.emplace_back(::dup(slave));
                ASSERT_TRUE(protocol.receive_client_traffic(frame.bytes, std::move(transferred),
                                                            server, catalogs->stock_commands,
                                                            sequence));
            }
            ASSERT_EQ(server.clients().front().session, session->id);
            std::optional<commands::CommandCompletion> completion;
            if (departure_kind == 2) {
                ASSERT_TRUE(server.create_session("reattached", "/bin/cat"));
                std::string body = "detach-client; display-message -p discarded";
                for (std::size_t index = 0; index <= control::maximum_commands_per_turn; ++index)
                    body += "; set-buffer -b detach-tail " + std::to_string(index);
                body += "; attach-session -t reattached; wait-for detach-wait; set-buffer -b "
                        "skipped never";
                const auto list =
                    commands::CommandList::from_control_text(catalogs->stock_commands, body);
                ASSERT_TRUE(list);
                const auto queue = ClientCommandQueue::borrow(server, *client);
                ASSERT_TRUE(queue);
                auto admitted = queue->get().enqueue_observed(
                    *list, commands::CommandContext{*client}, commands::CommandSource::submitted);
                ASSERT_TRUE(admitted);
                completion = std::move(*admitted);
                ASSERT_TRUE(
                    protocol.advance_command_queue(server, catalogs->stock_commands, sequence));
                EXPECT_NE(server.read_paste_buffer("detach-tail"),
                          std::to_string(control::maximum_commands_per_turn));
                const auto draining =
                    protocol.advance_server_driven_output(server, server.clients().front(), true);
                ASSERT_TRUE(draining);
                EXPECT_TRUE(draining->outbound_bytes.empty());
                EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
                ASSERT_TRUE(
                    protocol.advance_command_queue(server, catalogs->stock_commands, sequence));
                EXPECT_EQ(server.read_paste_buffer("detach-tail"),
                          std::to_string(control::maximum_commands_per_turn));
                EXPECT_TRUE(queue->get().waiting());
                EXPECT_FALSE(server.read_paste_buffer("skipped"));
            } else if (departure_kind == 3) {
                const auto list = commands::CommandList::from_control_text(
                    catalogs->stock_commands,
                    "detach-client; kill-session -t departure; set-buffer -b skipped never");
                const auto queue = ClientCommandQueue::borrow(server, *client);
                ASSERT_TRUE(list && queue);
                ASSERT_TRUE(queue->get().enqueue(*list, commands::CommandContext{*client},
                                                 commands::CommandSource::submitted));
                ASSERT_TRUE(
                    protocol.advance_command_queue(server, catalogs->stock_commands, sequence));
                EXPECT_FALSE(StockClientLifecycle::detach_requested(server, *client));
                EXPECT_FALSE(server.read_paste_buffer("skipped"));
            } else if (destroy_session)
                ASSERT_TRUE(server.kill_session(session->id));
            else
                ASSERT_TRUE(server.detach_client(*client));
            const auto departed =
                protocol.advance_server_driven_output(server, server.clients().front(), true);
            ASSERT_TRUE(departed);
            termios restored{};
            ASSERT_EQ(::tcgetattr(slave, &restored), 0);
            EXPECT_EQ(restored.c_iflag, original.c_iflag);
            EXPECT_EQ(restored.c_oflag, original.c_oflag);
            EXPECT_EQ(restored.c_cflag, original.c_cflag);
            EXPECT_EQ(restored.c_lflag, original.c_lflag);
            EXPECT_TRUE(std::ranges::equal(restored.c_cc, original.c_cc));
            EXPECT_EQ(::fcntl(slave, F_GETFL), original_flags);
            if (completion)
                EXPECT_EQ(completion->state(), commands::CommandCompletionState::cancelled);
            EXPECT_FALSE(departed->close_after_write);
            const Bytes payload = destroy_session
                                      ? Bytes{0, 0, 0, 0}
                                      : Bytes{'d', 'e', 'p', 'a', 'r', 't', 'u', 'r', 'e', 0};
            EXPECT_EQ(departed->outbound_bytes,
                      encode_imsg(
                          message_number(destroy_session ? TmuxMessage::exit : TmuxMessage::detach),
                          payload, profile));
            ASSERT_TRUE(protocol.next_protocol_deadline());
            const auto completed = protocol.receive_client_traffic(
                encode_imsg(message_number(TmuxMessage::exiting), {}, profile), {}, server,
                catalogs->stock_commands, sequence);
            ASSERT_TRUE(completed);
            EXPECT_TRUE(completed->close_after_write);
            EXPECT_EQ(completed->outbound_bytes,
                      encode_imsg(message_number(TmuxMessage::exited), {}, profile));
        }
    }
}

namespace {
/** @brief Select framing and initial attachment independently for control-client departure. */
struct ControlAttachmentCase {
    const TmuxProtocolProfile *profile; ///< Borrow one static protocol description.
    bool attached;                      ///< Whether identification attached the control client.
    const char *name;                   ///< Stable discovery suffix identifying this combination.
    bool detach = false; ///< Detach with existing queued work instead of killing the session.
};

/** @brief Run every framing and attachment combination with an independent server lifetime. */
class ControlAttachmentDeparture : public ::testing::TestWithParam<ControlAttachmentCase> {};

/** @brief Name each framing and attachment combination for filtered runs and failures. */
std::string
control_attachment_case_name(const ::testing::TestParamInfo<ControlAttachmentCase> &info) {
    return info.param.name;
}
} // namespace

/** @brief Attached control clients drain final records and exit; initially unattached ones stay
 * open.
 */
TEST_P(ControlAttachmentDeparture, DrainsFinalRecordsBeforeExit) {
    const auto &profile = *GetParam().profile;
    const bool attached = GetParam().attached;
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    SCOPED_TRACE(profile.name);
    SCOPED_TRACE(attached);
    Server server;
    const auto session = server.create_session("control-departure", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    std::array<int, 2> descriptors{};
    ASSERT_EQ(::pipe2(descriptors.data(), O_CLOEXEC | O_NONBLOCK), 0);
    posix::OwnedFd input_reader(descriptors[0]), input_writer(descriptors[1]);
    ASSERT_EQ(::pipe2(descriptors.data(), O_CLOEXEC | O_NONBLOCK), 0);
    posix::OwnedFd output_reader(descriptors[0]), output_writer(descriptors[1]);
    StockClientIdentification identification;
    identification.client_flags = 0x2000;
    identification.terminal_type = "dumb";
    identification.process_id = static_cast<std::uint32_t>(::getpid());
    StockCommandExchange exchange(profile);
    const std::vector<std::string> arguments =
        attached ? std::vector<std::string>{"attach-session", "-t", "control-departure"}
                 : std::vector<std::string>{"list-sessions"};
    const auto frames = exchange.begin_command(identification, arguments);
    ASSERT_TRUE(frames);
    AcceptedClientProtocol protocol(*client, catalogs->default_key_bindings);
    control::CommandSequence sequence;
    for (const auto &frame : *frames) {
        std::vector<posix::OwnedFd> transferred;
        if (frame.descriptor == StockClientDescriptor::standard_input)
            transferred.push_back(std::move(input_reader));
        else if (frame.descriptor == StockClientDescriptor::standard_output)
            transferred.push_back(std::move(output_writer));
        ASSERT_TRUE(protocol.receive_client_traffic(frame.bytes, std::move(transferred), server,
                                                    catalogs->stock_commands, sequence));
    }
    ASSERT_TRUE(protocol.advance_server_driven_output(server, server.clients().front(), true));
    if (GetParam().detach) {
        const auto queued = commands::CommandList::from_control_text(
            catalogs->stock_commands, "set-buffer -b already-queued kept");
        const auto queue = ClientCommandQueue::borrow(server, *client);
        ASSERT_TRUE(queued && queue);
        ASSERT_TRUE(queue->get().enqueue(*queued, commands::CommandContext{*client},
                                         commands::CommandSource::submitted));
        ASSERT_TRUE(RequestClientDetach::execute(server, {*client}));
        constexpr std::string_view late = "set-buffer -b after-departure rejected\n";
        ASSERT_EQ(::write(input_writer.get(), late.data(), late.size()),
                  static_cast<ssize_t>(late.size()));
        ASSERT_TRUE(protocol.advance_control_mode({.input_ready = true,
                                                   .input_closed = false,
                                                   .output_ready = false,
                                                   .output_closed = false,
                                                   .descriptor_failed = false},
                                                  server, catalogs->stock_commands, sequence));
        ASSERT_TRUE(protocol.advance_command_queue(server, catalogs->stock_commands, sequence));
        EXPECT_EQ(server.read_paste_buffer("already-queued"), "kept");
        EXPECT_FALSE(server.read_paste_buffer("after-departure"));
        EXPECT_EQ(server.sessions().size(), 1U);
    } else {
        ASSERT_TRUE(server.kill_session(session->id));
    }
    const auto departed =
        protocol.advance_server_driven_output(server, server.clients().front(), true);
    ASSERT_TRUE(departed);
    EXPECT_TRUE(departed->outbound_bytes.empty());
    EXPECT_FALSE(departed->close_after_write);
    const auto route = protocol.control_mode_route();
    ASSERT_TRUE(route);
    EXPECT_EQ(route->accepts_commands, !attached);
    EXPECT_TRUE(route->output_pending);
    const auto flushed = protocol.advance_control_mode({.input_ready = false,
                                                        .input_closed = false,
                                                        .output_ready = true,
                                                        .output_closed = false,
                                                        .descriptor_failed = false},
                                                       server, catalogs->stock_commands, sequence);
    ASSERT_TRUE(flushed);
    EXPECT_EQ(flushed->close_after_write, attached);
    EXPECT_EQ(flushed->outbound_bytes,
              attached ? encode_imsg(message_number(TmuxMessage::exit), Bytes{0, 0, 0, 0}, profile)
                       : Bytes{});
    std::array<char, 4096> output{};
    const auto received = ::read(output_reader.get(), output.data(), output.size());
    ASSERT_GT(received, 0);
    const std::string_view records(output.data(), static_cast<std::size_t>(received));
    EXPECT_NE(records.find("%end "), records.npos);
    if (!GetParam().detach) {
        EXPECT_NE(records.find("%sessions-changed\n"), records.npos);
        EXPECT_LT(records.find("%end "), records.find("%sessions-changed\n"));
    }
}

INSTANTIATE_TEST_SUITE_P(
    StockProtocols, ControlAttachmentDeparture,
    ::testing::Values(ControlAttachmentCase{&legacy_profile, false, "Imsg16Unattached"},
                      ControlAttachmentCase{&legacy_profile, true, "Imsg16Attached"},
                      ControlAttachmentCase{&modern_profile, false, "Imsg32Unattached"},
                      ControlAttachmentCase{&modern_profile, true, "Imsg32Attached"},
                      ControlAttachmentCase{&legacy_profile, true, "Imsg16Detached", true},
                      ControlAttachmentCase{&modern_profile, true, "Imsg32Detached", true}),
    control_attachment_case_name);

/** @brief Empty startup argv selects the registered default for ordinary and control clients. */
TEST(TmuxProtocol, EmptyStartupArgumentsRunDefaultWithoutChangingBlankControlInput) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const auto &profile : {legacy_profile, modern_profile}) {
        for (const bool control_mode : {false, true}) {
            SCOPED_TRACE(profile.name);
            SCOPED_TRACE(control_mode);
            int master = -1;
            int slave = -1;
            ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
            posix::OwnedFd master_owner(master);
            posix::OwnedFd slave_owner(slave);
            Server server;
            const auto client = StockClientLifecycle::accept(server);
            ASSERT_TRUE(client);
            StockClientIdentification identification;
            identification.client_flags = control_mode ? 0x2000 : 0;
            identification.terminal_type = "xterm-256color";
            identification.process_id = static_cast<std::uint32_t>(::getpid());
            StockCommandExchange exchange(profile);
            const auto frames = exchange.begin_command(identification, {});
            ASSERT_TRUE(frames);
            AcceptedClientProtocol protocol(*client, catalogs->default_key_bindings);
            control::CommandSequence sequence;
            Bytes replies;
            for (const auto &frame : *frames) {
                std::vector<posix::OwnedFd> transferred;
                if (frame.descriptor != StockClientDescriptor::none)
                    transferred.emplace_back(::dup(slave_owner.get()));
                const auto accepted =
                    protocol.receive_client_traffic(frame.bytes, std::move(transferred), server,
                                                    catalogs->stock_commands, sequence);
                ASSERT_TRUE(accepted);
                replies.insert(replies.end(), accepted->outbound_bytes.begin(),
                               accepted->outbound_bytes.end());
                EXPECT_FALSE(accepted->close_after_write);
            }
            const auto sessions = server.sessions();
            EXPECT_EQ(sessions.size(), 1U);
            if (sessions.empty())
                continue;
            EXPECT_EQ(sessions.front().name, "0");
            EXPECT_EQ(server.clients().front().session, sessions.front().id);
            if (!control_mode) {
                EXPECT_EQ(replies, encode_imsg(message_number(TmuxMessage::ready), {}, profile));
            } else {
                EXPECT_TRUE(replies.empty());
                ASSERT_TRUE(protocol.control_mode_route());
                ASSERT_EQ(::write(master_owner.get(), "\n", 1), 1);
                const auto blank =
                    protocol.advance_control_mode({.input_ready = true,
                                                   .input_closed = false,
                                                   .output_ready = true,
                                                   .output_closed = false,
                                                   .descriptor_failed = false},
                                                  server, catalogs->stock_commands, sequence);
                ASSERT_TRUE(blank);
                EXPECT_TRUE(blank->close_after_write);
                EXPECT_EQ(server.sessions().size(), 1U);
            }
        }
    }
}

/** @brief Observed blank input or EOF cancels a ready startup wait before its destructive suffix
 * can execute. */
TEST(TmuxProtocol, ExitInputCancelsReadyStartupBeforeSuffix) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const bool eof : {false, true}) {
        Server server;
        const auto session = server.create_session("retained", "/bin/cat");
        ASSERT_TRUE(session);
        const auto client = StockClientLifecycle::accept(server);
        ASSERT_TRUE(client);
        std::array<int, 2> descriptors{};
        ASSERT_EQ(::pipe(descriptors.data()), 0);
        posix::OwnedFd input_reader(descriptors[0]);
        posix::OwnedFd input_writer(descriptors[1]);
        ASSERT_EQ(::pipe(descriptors.data()), 0);
        posix::OwnedFd output_reader(descriptors[0]);
        posix::OwnedFd output_writer(descriptors[1]);
        ASSERT_GE(output_reader.get(), 0);
        StockClientIdentification identification;
        identification.client_flags = 0x2000;
        identification.terminal_type = "dumb";
        identification.process_id = 42;
        StockCommandExchange exchange(modern_profile);
        const std::vector<std::string> arguments{"wait-for",     "ready-cancel", ";",
                                                 "kill-session", "-t",           "retained"};
        const auto frames = exchange.begin_command(identification, arguments);
        ASSERT_TRUE(frames);
        AcceptedClientProtocol protocol(*client, catalogs->default_key_bindings);
        control::CommandSequence sequence;
        for (const auto &frame : *frames) {
            std::vector<posix::OwnedFd> transferred;
            if (frame.descriptor == StockClientDescriptor::standard_input)
                transferred.push_back(std::move(input_reader));
            else if (frame.descriptor == StockClientDescriptor::standard_output)
                transferred.push_back(std::move(output_writer));
            const auto accepted = protocol.receive_client_traffic(
                frame.bytes, std::move(transferred), server, catalogs->stock_commands, sequence);
            ASSERT_TRUE(accepted);
        }
        const auto queue = ClientCommandQueue::borrow(server, *client);
        ASSERT_TRUE(queue);
        ASSERT_TRUE(queue->get().waiting());
        ASSERT_TRUE(SignalWaitChannel::execute(server, {"ready-cancel"}));
        if (eof)
            input_writer.reset();
        else
            ASSERT_EQ(::write(input_writer.get(), "\n", 1), 1);
        const auto cancelled =
            protocol.advance_control_mode({.input_ready = true,
                                           .input_closed = eof,
                                           .output_ready = true,
                                           .output_closed = false,
                                           .descriptor_failed = false},
                                          server, catalogs->stock_commands, sequence);
        ASSERT_TRUE(cancelled);
        EXPECT_TRUE(cancelled->close_after_write);
        EXPECT_TRUE(queue->get().empty());
        const auto retained = server.sessions();
        ASSERT_EQ(retained.size(), 1U) << "exit input must win before a ready suffix fires";
        EXPECT_EQ(retained.front().id, session->id);
    }
}

/** @brief Descriptor markers distinguish imsg layouts even when their protocol versions match. */
TEST(TmuxProtocol, DetectionUsesHeaderEvidenceRatherThanReleaseGuessing) {
    const auto ambiguous_command_frame = encode_imsg(message_number(TmuxMessage::command));
    StockProfileDetector detector;
    EXPECT_EQ(detector.observe(std::span(ambiguous_command_frame).first(8)).status,
              StockProfileDetectionStatus::need_more);
    EXPECT_EQ(detector.observe(ambiguous_command_frame).status,
              StockProfileDetectionStatus::ambiguous);
    const auto modern = encode_imsg(message_number(TmuxMessage::identify_stdin), {}, modern_profile,
                                    DescriptorTransfer::follows);
    auto selected = detector.observe(modern);
    ASSERT_EQ(selected.status, StockProfileDetectionStatus::matched);
    ASSERT_TRUE(selected.profile);
    EXPECT_EQ(selected.profile->layout, ImsgHeaderLayout::length32_fd_marker);
    const auto legacy = encode_imsg(message_number(TmuxMessage::identify_stdin), {}, legacy_profile,
                                    DescriptorTransfer::follows);
    EXPECT_EQ(detector.observe(legacy).status, StockProfileDetectionStatus::unknown);
}
/** @brief Both declared codecs preserve descriptor markers and mask protocol version evidence. */
TEST(TmuxProtocol, DecodePreservesDescriptorTransferAndMaskedVersion) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        auto bytes = encode_imsg(message_number(TmuxMessage::identify_stdin), {}, profile,
                                 DescriptorTransfer::follows);
        bytes[9] = 1;
        auto decoded = decode_imsg_header(bytes);
        ASSERT_TRUE(decoded);
        EXPECT_TRUE(decoded->has_descriptor);
        EXPECT_EQ(decoded->version & profile.version_mask, profile.protocol_version);
        EXPECT_EQ(decoded->length, profile.header_bytes);
        StockProfileDetector detector;
        auto selected = detector.observe(bytes);
        ASSERT_EQ(selected.status, StockProfileDetectionStatus::matched);
        EXPECT_EQ(selected.profile->layout, profile.layout);
    }
}
/** @brief The tmux payload codec follows the selected host ABI and rejects incompatible profiles.
 */
TEST(TmuxProtocol, PayloadCodecUsesDeclaredHostAbi) {
    HostPayloadWriter writer(legacy_profile);
    writer.write_u32(0x01020304);
    writer.write_u64(0x0102030405060708);
    EXPECT_EQ(writer.bytes(),
              (Bytes{0x04, 0x03, 0x02, 0x01, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01}));

    HostPayloadReader reader(legacy_profile, writer.bytes());
    EXPECT_EQ(reader.read_u32(), 0x01020304U);
    EXPECT_EQ(reader.read_u64(), 0x0102030405060708ULL);
    EXPECT_TRUE(reader.finished());

    auto incompatible = legacy_profile;
    incompatible.payload_abi.byte_order = std::endian::big;
    EXPECT_THROW((HostPayloadWriter{incompatible}), std::invalid_argument);
}
/** @brief A stock command exchange emits identification and assembles command streams. */
TEST(TmuxProtocol, StockCommandExchangeOwnsOneCommandState) {
    StockCommandExchange command_exchange(modern_profile);
    StockClientIdentification identification;
    identification.terminal_type = "dumb";
    identification.working_directory = "/";
    identification.process_id = 42;
    const std::vector<std::string> arguments{"display-message", "-p", "#{version}"};
    const auto request = command_exchange.begin_command(identification, arguments);
    ASSERT_TRUE(request);
    ASSERT_GE(request->size(), 3U);

    const auto first = decode_imsg_header(request->at(0).bytes);
    const auto second = decode_imsg_header(request->at(1).bytes);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_EQ(first->type, message_number(TmuxMessage::identify_longflags));
    EXPECT_EQ(second->type, message_number(TmuxMessage::identify_longflags));
    EXPECT_EQ(request->at(request->size() - 4).descriptor, StockClientDescriptor::standard_output);

    const auto command_header = decode_imsg_header(request->back().bytes);
    ASSERT_TRUE(command_header);
    EXPECT_EQ(command_header->type, message_number(TmuxMessage::command));
    const auto decoded_arguments = decode_command_arguments(
        modern_profile,
        std::span(request->back().bytes)
            .subspan(imsg_header_bytes, command_header->length - imsg_header_bytes));
    ASSERT_TRUE(decoded_arguments);
    EXPECT_EQ(*decoded_arguments, arguments);

    HostPayloadWriter open_payload(modern_profile);
    open_payload.write_u32(1);
    open_payload.write_u32(1);
    open_payload.write_u32(0);
    const auto opened = command_exchange.receive_server_traffic(
        encode_imsg(message_number(TmuxMessage::write_open), open_payload.bytes(), modern_profile));
    ASSERT_TRUE(opened);
    ASSERT_EQ(opened->client_replies.size(), 1U);
    const auto ready_header = decode_imsg_header(opened->client_replies.front().bytes);
    ASSERT_TRUE(ready_header);
    EXPECT_EQ(ready_header->type, message_number(TmuxMessage::write_ready));

    HostPayloadWriter data_payload(modern_profile);
    data_payload.write_u32(1);
    data_payload.write_bytes("3.7\n");
    HostPayloadWriter exit_payload(modern_profile);
    exit_payload.write_u32(0);
    Bytes response =
        encode_imsg(message_number(TmuxMessage::write_data), data_payload.bytes(), modern_profile);
    const auto exited =
        encode_imsg(message_number(TmuxMessage::exit), exit_payload.bytes(), modern_profile);
    response.insert(response.end(), exited.begin(), exited.end());

    const auto completed = command_exchange.receive_server_traffic(response);
    ASSERT_TRUE(completed);
    ASSERT_TRUE(completed->completed_command);
    EXPECT_EQ(completed->completed_command->exit_status, 0);
    EXPECT_EQ(completed->completed_command->standard_output, (Bytes{'3', '.', '7', '\n'}));
    EXPECT_TRUE(completed->completed_command->standard_error.empty());
}
/** @brief Profiles declare host ABI, messages, identification, grammar, and shared codec family. */
TEST(TmuxProtocol, ProfilesCarryCompleteWireDeclarations) {
    for (const auto &profile : {legacy_profile, modern_profile}) {
        EXPECT_TRUE(profile_matches_host(profile));
        EXPECT_EQ(profile.payload_abi.int_bytes, 4);
        EXPECT_EQ(profile.identification.completion, TmuxMessage::identify_done);
        EXPECT_EQ(profile.identification.max_bytes, 65536U);
        ASSERT_FALSE(profile.identification.sequence.empty());
        EXPECT_EQ(profile.identification.sequence.back().value,
                  TmuxIdentificationValue::completion);
        EXPECT_EQ(profile.control_mode.begin_guard, "%begin");
        EXPECT_TRUE(profile.control_mode.pause_continue_notifications);
        EXPECT_EQ(profile.codec, TmuxCodecFamily::host_order_imsg_v8);
        const auto *stdin_message =
            message_description(profile.messages, message_number(TmuxMessage::identify_stdin));
        ASSERT_NE(stdin_message, nullptr);
        ASSERT_TRUE(stdin_message->from_client);
        EXPECT_FALSE(stdin_message->from_server);
        EXPECT_EQ(stdin_message->from_client->descriptor, TmuxDescriptorRule::required);
        EXPECT_EQ(stdin_message->from_client->payload, TmuxPayloadLayout::empty);

        const auto *shell_message =
            message_description(profile.messages, message_number(TmuxMessage::shell));
        ASSERT_NE(shell_message, nullptr);
        ASSERT_TRUE(shell_message->from_client);
        ASSERT_TRUE(shell_message->from_server);
        EXPECT_EQ(shell_message->from_client->payload, TmuxPayloadLayout::empty);
        EXPECT_EQ(shell_message->from_server->payload, TmuxPayloadLayout::nul_terminated_bytes);

        EXPECT_NE(message_description(profile.messages, message_number(TmuxMessage::exec)),
                  nullptr);
        EXPECT_NE(message_description(profile.messages, message_number(TmuxMessage::flags)),
                  nullptr);
        EXPECT_NE(message_description(profile.messages, message_number(TmuxMessage::read_cancel)),
                  nullptr);
        EXPECT_NE(message_description(profile.messages, message_number(TmuxMessage::write_done)),
                  nullptr);
    }

    EXPECT_EQ(legacy_profile.identification.sequence.front().message, TmuxMessage::identify_flags);
    EXPECT_EQ(modern_profile.identification.sequence[0].message, TmuxMessage::identify_longflags);
    EXPECT_EQ(modern_profile.identification.sequence[1].message, TmuxMessage::identify_longflags);

    auto malformed = encode_imsg(message_number(TmuxMessage::identify_term), {'x'});
    const auto header = decode_imsg_header(malformed);
    ASSERT_TRUE(header);
    EXPECT_FALSE(validate_client_message(
        legacy_profile, *header,
        std::span(malformed).subspan(imsg_header_bytes, malformed.size() - imsg_header_bytes)));
    auto valid = encode_imsg(message_number(TmuxMessage::identify_term), {'x', 0});
    const auto valid_header = decode_imsg_header(valid);
    ASSERT_TRUE(valid_header);
    EXPECT_TRUE(validate_client_message(
        legacy_profile, *valid_header,
        std::span(valid).subspan(imsg_header_bytes, valid.size() - imsg_header_bytes)));
}
/** @brief Reserved flags, invalid lengths, and unsupported versions cannot establish a profile. */
TEST(TmuxProtocol, MalformedTrafficIsRejected) {
    auto bytes = encode_imsg(message_number(TmuxMessage::identify_stdin));
    bytes[6] = 2;
    EXPECT_FALSE(decode_imsg_header(bytes));
    StockProfileDetector detector;
    EXPECT_EQ(detector.observe(bytes).status, StockProfileDetectionStatus::unknown);
    bytes = encode_imsg(message_number(TmuxMessage::identify_stdin));
    bytes[8] = 255;
    EXPECT_EQ(detector.observe(bytes).status, StockProfileDetectionStatus::unknown);
}

/** @brief Policy reports tested interactive limits without inferring a release from framing.
 */
TEST(TmuxProtocol, CompatibilitySeparatesEvidenceFromReleaseClaims) {
    const auto report = TmuxCompatibilityPolicy{}.assess(
        legacy_profile, ProtocolDirection::stock_client_to_cxx_server, ConnectionMode::interactive);
    EXPECT_TRUE(report.release.empty());
    EXPECT_TRUE(report.release_uncertain);
    EXPECT_EQ(report.tier, SupportTier::general);
    EXPECT_EQ(report.support, CapabilitySupport::limited);
    EXPECT_EQ(report.verification, CompatibilityVerification::tested_subset);
    EXPECT_EQ(report.quirks,
              (std::vector<std::string>{
                  "layout_requests_validate_before_effects", "zoom_resize_commits_final_geometry",
                  "hook_assignments_validate_before_effects", "pane_exit_keeps_surviving_zoom",
                  "hook_inspection_uses_modern_escaping", "pane_hook_formats_include_window",
                  "key_inspection_uses_stdout", "copy_keys_store_server_buffer"}));
    EXPECT_FALSE(report.evidence.empty());

    const auto control = TmuxCompatibilityPolicy{}.assess(
        legacy_profile, ProtocolDirection::stock_client_to_cxx_server, ConnectionMode::control);
    EXPECT_TRUE(std::ranges::contains(control.quirks, "unattached_control_channel_stays_open"));
    EXPECT_TRUE(std::ranges::contains(
        control.limitations,
        "commands remain available after initially unattached startup; selected-session "
        "destruction exits attached clients"));
    EXPECT_TRUE(std::ranges::contains(control.limitations,
                                      "echo-disabled -CC control transport is unsupported"));
    EXPECT_TRUE(std::ranges::contains(
        control.limitations,
        "no-output, pause-after, and wait-exit control flags are rejected before effects"));
    EXPECT_TRUE(std::ranges::contains(
        control.evidence,
        "attached control clients receive session selection, committed session catalog and rename "
        "notifications, and new linked-pane output"));
    EXPECT_TRUE(std::ranges::contains(
        control.limitations,
        "pane output preserves per-pane byte order without reconstructing cross-pane chronology"));
    EXPECT_FALSE(std::ranges::contains(
        control.limitations, "control-client session attachment and switching are unsupported"));
    EXPECT_TRUE(std::ranges::contains(
        control.limitations,
        "a metadata observation gap closes the control client instead of resynchronizing it"));
    EXPECT_TRUE(std::ranges::contains(
        control.limitations, "control metadata retains at most 4096 committed session events"));

    const auto reverse = TmuxCompatibilityPolicy{}.assess(
        modern_profile, ProtocolDirection::cxx_client_to_stock_server, ConnectionMode::command);
    EXPECT_EQ(reverse.tier, SupportTier::unsupported);
    EXPECT_EQ(reverse.verification, CompatibilityVerification::unverified);

    const auto verified_reverse = TmuxCompatibilityPolicy{}.assess_stock_server(
        modern_profile, "3.7", ConnectionMode::command);
    EXPECT_EQ(verified_reverse.release, "3.7");
    EXPECT_FALSE(verified_reverse.release_uncertain);
    EXPECT_EQ(verified_reverse.tier, SupportTier::general);
    EXPECT_EQ(verified_reverse.support, CapabilitySupport::limited);
    EXPECT_EQ(verified_reverse.verification, CompatibilityVerification::tested_subset);
    EXPECT_TRUE(verified_reverse.commands.empty());

    for (const auto &profile : {legacy_profile, modern_profile}) {
        const auto release = profile.layout == legacy_profile.layout ? "3.4" : "3.7";
        const auto interactive = TmuxCompatibilityPolicy{}.assess_stock_server(
            profile, release, ConnectionMode::interactive);
        EXPECT_EQ(interactive.tier, SupportTier::general);
        EXPECT_EQ(interactive.support, CapabilitySupport::limited);
        EXPECT_EQ(interactive.verification, CompatibilityVerification::tested_subset);
        EXPECT_FALSE(interactive.release_uncertain);
        EXPECT_TRUE(interactive.commands.empty());
        for (const auto limitation :
             {"attachment requires an explicit socket and target; autostart and discovery are "
              "unsupported",
              "standard terminfo capabilities only; extended feature inference is unsupported",
              "local file streams are unsupported", "detachkill parent SIGHUP is unsupported",
              "server-requested shell execution is unsupported"})
            EXPECT_TRUE(std::ranges::contains(interactive.limitations, limitation)) << limitation;
        const auto unverified_interactive = TmuxCompatibilityPolicy{}.assess(
            profile, ProtocolDirection::cxx_client_to_stock_server, ConnectionMode::interactive);
        EXPECT_EQ(unverified_interactive.tier, SupportTier::unsupported);
        EXPECT_EQ(unverified_interactive.verification, CompatibilityVerification::unverified);
        const auto control_server = TmuxCompatibilityPolicy{}.assess_stock_server(
            profile, release, ConnectionMode::control);
        EXPECT_EQ(control_server.tier, SupportTier::unsupported);
        EXPECT_EQ(control_server.verification, CompatibilityVerification::unverified);
        const auto unknown_server = TmuxCompatibilityPolicy{}.assess_stock_server(
            profile, "unknown", ConnectionMode::interactive);
        EXPECT_EQ(unknown_server.tier, SupportTier::unsupported);
        EXPECT_EQ(unknown_server.verification, CompatibilityVerification::unverified);
        const auto mismatched_server = TmuxCompatibilityPolicy{}.assess_stock_server(
            profile, release == std::string_view("3.4") ? "3.7" : "3.4",
            ConnectionMode::interactive);
        EXPECT_EQ(mismatched_server.tier, SupportTier::unsupported);
        EXPECT_EQ(mismatched_server.verification, CompatibilityVerification::unverified);
    }
}
} // namespace tmux_cxx::protocol::tmux
