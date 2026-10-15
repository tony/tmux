#include "configuration/startup_configuration.hpp"

#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "configuration/server_startup_configuration.hpp"
#include "platform/posix/owned_fd.hpp"
#include "server/api_catalogs.hpp"
#include "text/utf8.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <pty.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace tmux_cxx::configuration {
namespace {
/** @brief Construct a startup failure with independently chosen completion and source metadata. */
commands::CommandQueueEvent failure(std::string message, commands::CommandQueueEventKind kind,
                                    bool finished = false,
                                    commands::CommandLocation location = {}) {
    return {commands::CommandSource::startup, kind,
            std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, std::move(message)}),
            finished, std::move(location)};
}
} // namespace

/** @brief Reject unsafe paths before queue admission while accepting absent or nonexistent files.
 */
TEST(StartupConfiguration, ValidatesSelectionWithoutReadingFiles) {
    StartupConfiguration startup;
    EXPECT_TRUE(startup.finished());
    EXPECT_FALSE(startup.configure("relative.conf"));
    EXPECT_FALSE(startup.configure(""));
    EXPECT_FALSE(startup.configure(std::string("/bad\0path", 9)));
    EXPECT_FALSE(startup.configure("/" + std::string(4096, 'x')));
    const auto glob = startup.configure("/startup*.conf");
    ASSERT_FALSE(glob);
    EXPECT_EQ(glob.error().code, TmuxErrorCode::unsupported);
    ASSERT_TRUE(startup.configure("/" + std::string(4095, 'x')));
    EXPECT_FALSE(startup.finished());
    ASSERT_TRUE(startup.configure("/nonexistent/startup.conf"));
    ASSERT_TRUE(startup.configure(std::nullopt));
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{11}));
    EXPECT_TRUE(queue.empty());
    EXPECT_TRUE(startup.finished());
    EXPECT_FALSE(startup.blocks(ClientId{11}));
}

/** @brief A native-first admission stays clientless and never acquires a later client barrier. */
TEST(StartupConfiguration, NativeFirstAdmissionCannotClaimLaterClient) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, std::nullopt));
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{22}));
    EXPECT_FALSE(startup.blocks(ClientId{22}));
    EXPECT_FALSE(startup.configure("/replacement.conf"));
    Server server;
    const auto head = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(head && head->outcome);
    EXPECT_EQ(head->source, commands::CommandSource::startup);
    EXPECT_FALSE(head->list_finished);
    startup.observe(*head);
    EXPECT_FALSE(startup.finished());
    const auto diagnostic = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(diagnostic && !diagnostic->outcome);
    EXPECT_EQ(diagnostic->kind, commands::CommandQueueEventKind::source_file_read_error);
    startup.observe(*diagnostic);
    EXPECT_TRUE(startup.finished());
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{22}));
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(startup.blocks(ClientId{22}));
}

/** @brief Hold only the first client until the source head and its deferred diagnostics retire. */
TEST(StartupConfiguration, BarrierWaitsForWholeAdmissionWithoutFailingClientCommands) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{33}));
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{44}));
    EXPECT_TRUE(startup.blocks(ClientId{33}));
    EXPECT_FALSE(startup.blocks(ClientId{44}));
    Server server;
    const auto head = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(head && head->outcome);
    startup.observe(*head);
    EXPECT_TRUE(startup.blocks(ClientId{33}));
    EXPECT_FALSE(startup.finished());
    const auto diagnostic = queue.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(diagnostic && !diagnostic->outcome && diagnostic->list_finished);
    startup.observe(*diagnostic);
    EXPECT_TRUE(startup.finished());
    EXPECT_FALSE(startup.blocks(ClientId{33}));
    EXPECT_EQ(startup.initial_client(), ClientId{33});
    ASSERT_EQ(startup.causes().size(), 1U);
    EXPECT_EQ(startup.causes().front(), diagnostic->outcome.error().message);
    commands::CommandQueue client;
    auto command = commands::CommandList::from_control_text(catalogs->stock_commands,
                                                            "set-buffer -b initial success");
    ASSERT_TRUE(command);
    ASSERT_TRUE(client.enqueue(*command, {}, commands::CommandSource::startup));
    const auto outcome = client.advance_one(server, &catalogs->stock_commands);
    ASSERT_TRUE(outcome && outcome->outcome);
    EXPECT_EQ(*server.read_paste_buffer("initial"), "success");
}

/** @brief Disconnect releases the hold without cancelling server work or selecting another client.
 */
TEST(StartupConfiguration, DisconnectPreservesServerWorkAndNeverReassignsBarrier) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{55}));
    startup.disconnect(ClientId{66});
    EXPECT_TRUE(startup.blocks(ClientId{55}));
    startup.disconnect(ClientId{55});
    EXPECT_FALSE(startup.blocks(ClientId{55}));
    EXPECT_FALSE(startup.initial_client());
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{66}));
    EXPECT_FALSE(startup.blocks(ClientId{66}));
    EXPECT_FALSE(queue.empty());
    Server server;
    while (!queue.empty()) {
        const auto event = queue.advance_one(server, &catalogs->stock_commands);
        ASSERT_TRUE(event);
        startup.observe(*event);
    }
    EXPECT_TRUE(startup.finished());
    EXPECT_FALSE(startup.causes().empty());
}

/** @brief Rejected queue admission retains eligibility without claiming a barrier or losing
 * configuration. */
TEST(StartupConfiguration, FailedAdmissionDoesNotConsumeStartup) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    commands::CommandQueue queue;
    for (std::size_t index = 0; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(queue.enqueue_error({TmuxErrorCode::io, "occupied"},
                                        commands::CommandSource::submitted));
    const auto rejected = startup.begin(queue, catalogs->stock_commands, ClientId{77});
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    EXPECT_FALSE(startup.started());
    EXPECT_FALSE(startup.blocks(ClientId{77}));
    queue.clear();
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{88}));
    EXPECT_TRUE(startup.blocks(ClientId{88}));
}

/** @brief Prefix runtime origins, retain preformatted diagnostics, and ignore successful output or
 * unrelated events. */
TEST(StartupConfiguration, RetainsFailureOriginsUntilCompletion) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, ClientId{99}));
    auto unrelated = failure("unrelated", commands::CommandQueueEventKind::fired, true);
    unrelated.source = commands::CommandSource::submitted;
    startup.observe(unrelated);
    EXPECT_FALSE(startup.finished());
    startup.observe(
        {commands::CommandSource::startup, commands::CommandQueueEventKind::fired,
         commands::CommandOutcome{"discarded output", commands::ClientContinuation::unchanged},
         false});
    EXPECT_TRUE(startup.causes().empty());
    startup.observe(failure("missing pane", commands::CommandQueueEventKind::resumed, false,
                            {std::make_shared<const std::string>("/nested.conf"), 7}));
    startup.observe(failure("/nested.conf:9: unknown command",
                            commands::CommandQueueEventKind::source_file_configuration_error, false,
                            {std::make_shared<const std::string>("/unused.conf"), 1}));
    EXPECT_TRUE(startup.blocks(ClientId{99}));
    startup.observe(failure("/missing.conf: No such file",
                            commands::CommandQueueEventKind::source_file_read_error, true));
    ASSERT_EQ(startup.causes().size(), 3U);
    EXPECT_EQ(startup.causes()[0], "/nested.conf:7: missing pane");
    EXPECT_EQ(startup.causes()[1], "/nested.conf:9: unknown command");
    EXPECT_EQ(startup.causes()[2], "/missing.conf: No such file");
    EXPECT_TRUE(startup.finished());
    startup.observe(failure("late", commands::CommandQueueEventKind::fired, true));
    EXPECT_EQ(startup.causes().size(), 3U);
}

/** @brief Bound retained cause count and byte storage while remembering discarded diagnostics. */
TEST(StartupConfiguration, BoundsRetainedCauseCountAndBytes) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration count;
    commands::CommandQueue count_queue;
    ASSERT_TRUE(count.configure("/count.conf"));
    ASSERT_TRUE(count.begin(count_queue, catalogs->stock_commands, std::nullopt));
    for (unsigned index = 0; index < 256; ++index)
        count.observe(failure("cause", commands::CommandQueueEventKind::fired));
    EXPECT_FALSE(count.causes_truncated());
    count.observe(failure("overflow", commands::CommandQueueEventKind::fired, true));
    EXPECT_TRUE(count.finished());
    EXPECT_TRUE(count.causes_truncated());
    EXPECT_EQ(count.causes().size(), 256U);
    StartupConfiguration bytes;
    commands::CommandQueue bytes_queue;
    ASSERT_TRUE(bytes.configure("/bytes.conf"));
    ASSERT_TRUE(bytes.begin(bytes_queue, catalogs->stock_commands, std::nullopt));
    bytes.observe(failure(std::string(65535, 'a'), commands::CommandQueueEventKind::fired));
    bytes.observe(failure(std::string(65535, 'b'), commands::CommandQueueEventKind::fired));
    EXPECT_FALSE(bytes.causes_truncated());
    bytes.observe(failure("overflow", commands::CommandQueueEventKind::fired, true));
    EXPECT_TRUE(bytes.finished());
    EXPECT_TRUE(bytes.causes_truncated());
    ASSERT_EQ(bytes.causes().size(), 2U);
    std::size_t retained_bytes = 0;
    for (const auto &cause : bytes.causes())
        retained_bytes += cause.size() + 1;
    EXPECT_EQ(retained_bytes, 128U * 1024U);
}

/** @brief Preserve Unicode while escaping unsafe diagnostic bytes within the retained text budget.
 */
TEST(StartupConfiguration, NormalizesDiagnosticBytesBeforeApplyingRetentionBounds) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    StartupConfiguration startup;
    commands::CommandQueue queue;
    ASSERT_TRUE(startup.configure("/startup.conf"));
    ASSERT_TRUE(startup.begin(queue, catalogs->stock_commands, std::nullopt));
    const auto filename = std::string("/tmp/") + static_cast<char>(0xff) + "café\n.conf";
    const auto message = std::string("Unicode é € 🚀 ") + static_cast<char>(0xff) +
                         std::string("\0\t\n\r\x1b\x7f", 6) + "\xc0\xaf\xe2\x82";
    startup.observe(failure(message, commands::CommandQueueEventKind::resumed, true,
                            {std::make_shared<const std::string>(filename), 12}));
    ASSERT_EQ(startup.causes().size(), 1U);
    EXPECT_EQ(startup.causes().front(), "/tmp/\\xFFcafé\\x0A.conf:12: Unicode é € 🚀 "
                                        "\\xFF\\x00\\x09\\x0A\\x0D\\x1B\\x7F\\xC0\\xAF\\xE2\\x82");
    EXPECT_TRUE(text::valid_utf8(startup.causes().front()));
    EXPECT_FALSE(startup.causes_truncated());

    StartupConfiguration bytes;
    commands::CommandQueue bytes_queue;
    ASSERT_TRUE(bytes.configure("/bytes.conf"));
    ASSERT_TRUE(bytes.begin(bytes_queue, catalogs->stock_commands, std::nullopt));
    bytes.observe(failure(std::string(32768, static_cast<char>(0xff)),
                          commands::CommandQueueEventKind::fired));
    EXPECT_TRUE(bytes.causes().empty());
    EXPECT_TRUE(bytes.causes_truncated());
    bytes.observe(failure(std::string(32767, static_cast<char>(0xff)),
                          commands::CommandQueueEventKind::fired));
    bytes.observe(failure("xy", commands::CommandQueueEventKind::fired, true));
    ASSERT_EQ(bytes.causes().size(), 2U);
    EXPECT_EQ(bytes.causes()[0].size(), 131068U);
    EXPECT_EQ(bytes.causes()[0].substr(0, 8), "\\xFF\\xFF");
    EXPECT_EQ(bytes.causes()[1], "xy");
    EXPECT_TRUE(text::valid_utf8(bytes.causes()[0]));
    EXPECT_EQ(bytes.causes()[0].size() + bytes.causes()[1].size() + 2, 131072U);
    EXPECT_TRUE(bytes.finished());
}

/** @brief Exceptional identification ordering preserves stored terminal quirks and their mode
 * transitions. */
TEST(StartupConfiguration, FirstIdentifiedQuirkPreservesTerminalCompatibility) {
    namespace wire = protocol::tmux;
    constexpr auto ordering = wire::ProtocolQuirk::first_identified_client_starts_configuration;
    constexpr auto terminal = wire::ProtocolQuirk::zero_terminal_dimensions_use_defaults;
    const auto ordering_name = wire::protocol_quirk(ordering).name;
    const auto terminal_name = wire::protocol_quirk(terminal).name;
    const wire::TmuxCompatibilityPolicy policy;
    for (const auto mode : {wire::ConnectionMode::command, wire::ConnectionMode::control,
                            wire::ConnectionMode::interactive}) {
        auto forward = policy.assess(wire::legacy_profile,
                                     wire::ProtocolDirection::stock_client_to_cxx_server, mode);
        EXPECT_TRUE(wire::activate_protocol_quirk(forward, ordering));
        EXPECT_TRUE(std::ranges::contains(forward.quirks, ordering_name));
        auto reverse = policy.assess(wire::legacy_profile,
                                     wire::ProtocolDirection::cxx_client_to_stock_server, mode);
        EXPECT_FALSE(wire::activate_protocol_quirk(reverse, ordering));
        EXPECT_FALSE(std::ranges::contains(reverse.quirks, ordering_name));
    }

    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    int master = -1;
    int slave = -1;
    ASSERT_EQ(::openpty(&master, &slave, nullptr, nullptr, nullptr), 0);
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    const winsize zero_size{};
    ASSERT_EQ(::ioctl(slave_owner.get(), TIOCSWINSZ, &zero_size), 0);
    for (const bool older_unidentified : {false, true}) {
        SCOPED_TRACE(older_unidentified);
        Server server;
        if (older_unidentified)
            ASSERT_TRUE(StockClientLifecycle::accept(server));
        const auto client = StockClientLifecycle::accept(server);
        ASSERT_TRUE(client);
        auto admitted =
            policy.assess(wire::legacy_profile, wire::ProtocolDirection::stock_client_to_cxx_server,
                          wire::ConnectionMode::command);
        ASSERT_TRUE(StockClientLifecycle::identify_terminal(
            server, *client, posix::OwnedFd(::dup(slave_owner.get())),
            posix::OwnedFd(::dup(slave_owner.get())), admitted));
        EXPECT_FALSE(std::ranges::contains(admitted.quirks, terminal_name));
        auto &startup = ServerStartupConfiguration::borrow(server);
        ASSERT_TRUE(startup.configure("/startup.conf"));
        ASSERT_TRUE(ServerStartupConfiguration::begin_stock(server, catalogs->stock_commands,
                                                            *client, admitted));
        EXPECT_TRUE(startup.blocks(*client));
        const auto stored = server.stock_client_compatibility(*client);
        ASSERT_TRUE(stored);
        EXPECT_EQ(stored->quirks, admitted.quirks);
        EXPECT_EQ(stored->limitations, admitted.limitations);
        EXPECT_TRUE(std::ranges::contains(admitted.quirks, terminal_name));
        EXPECT_EQ(std::ranges::contains(admitted.quirks, ordering_name), older_unidentified);
        auto interactive =
            policy.assess(wire::legacy_profile, wire::ProtocolDirection::stock_client_to_cxx_server,
                          wire::ConnectionMode::interactive);
        wire::retain_protocol_quirks(admitted, interactive);
        EXPECT_TRUE(std::ranges::contains(interactive.quirks, terminal_name));
        EXPECT_EQ(std::ranges::contains(interactive.quirks, ordering_name), older_unidentified);
        StockClientLifecycle::disconnect(server, *client);
    }
}
} // namespace tmux_cxx::configuration
