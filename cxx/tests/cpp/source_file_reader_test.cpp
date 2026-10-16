#include "configuration/source_file_reader.hpp"

#include "configuration/server_source_files.hpp"
#include "configuration/server_startup_configuration.hpp"
#include "hook/server_hook_events.hpp"
#include "hook/server_hook_tables.hpp"
#include "platform/posix/owned_fd.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"
#include "session/session_hooks.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace tmux_cxx::configuration {
namespace {
/** @brief Remove only the source files and FIFO created in this fixture's unique directory. */
struct SourceDirectory {
    /** @brief Create a private directory for real local helper acquisition. */
    SourceDirectory() {
        auto pattern = (std::filesystem::path(TMUX_CXX_TEST_DAEMON).parent_path() / "test_tmp" /
                        "tmux-cxx-source-XXXXXX")
                           .string();
        const auto directory = ::mkdtemp(pattern.data());
        if (directory)
            path = directory;
    }
    /** @brief Remove this owned directory after reader and file-descriptor cleanup. */
    ~SourceDirectory() {
        std::error_code ignored;
        if (!path.empty())
            std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path; ///< Unique directory owned exclusively by this fixture.
};

/** @brief Await actual helper readiness within one fixed deadline without retry sleeps. */
Result<std::string> complete_local_read(SourceFileReader &reader, SourceFileRead &read) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    for (;;) {
        reader.advance();
        auto completed = read.take();
        if (!completed)
            return std::unexpected(completed.error());
        if (*completed)
            return std::move(**completed);
        const auto routes = reader.readiness_routes();
        if (routes.empty())
            return std::unexpected(TmuxError{TmuxErrorCode::io, "pending read has no readiness"});
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0)
            return std::unexpected(TmuxError{TmuxErrorCode::timeout, "local fixture read expired"});
        std::vector<pollfd> descriptors;
        for (const auto &route : routes)
            descriptors.push_back({route.descriptor, route.events, 0});
        if (::poll(descriptors.data(), descriptors.size(), static_cast<int>(remaining.count())) <=
            0)
            return std::unexpected(TmuxError{TmuxErrorCode::timeout, "local fixture not ready"});
        for (std::size_t index = 0; index < routes.size(); ++index) {
            if (descriptors[index].revents != 0)
                reader.advance_ready(routes[index].id, descriptors[index].revents);
        }
    }
}

/** @brief Reap canceled owned helpers through readiness without extending the fixed cleanup bound.
 */
bool drain_reader(SourceFileReader &reader) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    while (!reader.drained()) {
        reader.advance();
        if (reader.drained())
            return true;
        const auto routes = reader.readiness_routes();
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (routes.empty() || remaining.count() <= 0)
            return false;
        std::vector<pollfd> descriptors;
        for (const auto &route : routes)
            descriptors.push_back({route.descriptor, route.events, 0});
        if (::poll(descriptors.data(), descriptors.size(), static_cast<int>(remaining.count())) <=
            0)
            return false;
        for (std::size_t index = 0; index < routes.size(); ++index) {
            if (descriptors[index].revents != 0)
                reader.advance_ready(routes[index].id, descriptors[index].revents);
        }
    }
    return true;
}
} // namespace

/** @brief Own exact client-read bytes, bounded OPEN extraction, and a single terminal result. */
TEST(SourceFileReader, ClientReadsOwnBytesAndTerminalResults) {
    SourceFileReader reader;
    EXPECT_FALSE(reader.read_client(ClientId{}, "source.conf"));
    EXPECT_FALSE(reader.read_client(ClientId{1}, ""));
    EXPECT_FALSE(reader.read_client(ClientId{1}, std::string("bad\0path", 8)));
    EXPECT_FALSE(reader.read_client(ClientId{1}, std::string(4097, 'x')));
    auto first = reader.read_client(ClientId{1}, "first.conf");
    auto second = reader.read_client(ClientId{1}, "-", true);
    auto other = reader.read_client(ClientId{2}, "other.conf");
    ASSERT_TRUE(first && second && other);
    EXPECT_FALSE(*first->take());
    const auto opens = reader.pending_client_reads(ClientId{1}, 1);
    ASSERT_EQ(opens.size(), 1U);
    EXPECT_EQ(opens.front().path, "first.conf");
    EXPECT_FALSE(opens.front().standard_input);
    const auto standard_input = reader.pending_client_reads(ClientId{1});
    ASSERT_EQ(standard_input.size(), 1U);
    EXPECT_TRUE(standard_input.front().standard_input);
    EXPECT_TRUE(reader.pending_client_reads(ClientId{1}).empty());
    ASSERT_TRUE(reader.append(opens.front().id, std::string_view("one\0", 4)));
    ASSERT_TRUE(reader.append(opens.front().id, "two"));
    EXPECT_FALSE(*first->take());
    ASSERT_TRUE(reader.finish(opens.front().id, 0));
    auto moved = std::move(*first);
    const auto contents = moved.take();
    ASSERT_TRUE(contents && *contents);
    EXPECT_EQ(**contents, std::string("one\0two", 7));
    const auto repeated = moved.take();
    ASSERT_FALSE(repeated);
    EXPECT_EQ(repeated.error().code, TmuxErrorCode::invalid_argument);
    ASSERT_TRUE(reader.finish(standard_input.front().id, ENOENT));
    const auto missing = second->take();
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
    reader.cancel_client(ClientId{1});
    EXPECT_FALSE(*other->take());
    reader.close();
    const auto closed = other->take();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
}

/** @brief Bound active resources and preserve overflow or cancellation through late completion. */
TEST(SourceFileReader, BoundsAndCancellationRetainTransportOwnership) {
    SourceFileReader reader;
    std::vector<SourceFileRead> reads;
    for (std::size_t index = 0; index < source_file_read_limit; ++index) {
        auto read = reader.read_client(ClientId{1}, "source.conf");
        ASSERT_TRUE(read);
        reads.push_back(std::move(*read));
    }
    const auto rejected = reader.read_client(ClientId{1}, "excess.conf");
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    const auto opens = reader.pending_client_reads(ClientId{1});
    ASSERT_EQ(opens.size(), source_file_read_limit);
    reads.front().cancel();
    EXPECT_TRUE(reader.cancelled(opens.front().id));
    EXPECT_FALSE(reader.read_client(ClientId{1}, "still-closing.conf"));
    ASSERT_TRUE(reader.finish(opens.front().id, 0));
    const auto canceled = reads.front().take();
    ASSERT_FALSE(canceled);
    EXPECT_EQ(canceled.error().code, TmuxErrorCode::cancelled);
    auto replacement = reader.read_client(ClientId{2}, "replacement.conf");
    ASSERT_TRUE(replacement);
    ASSERT_TRUE(reader.append(opens[1].id, std::string(source_file_byte_limit, 'x')));
    const auto oversized = reader.append(opens[1].id, "x");
    ASSERT_FALSE(oversized);
    EXPECT_EQ(oversized.error().code, TmuxErrorCode::backpressure);
    EXPECT_TRUE(reader.cancelled(opens[1].id));
    ASSERT_TRUE(reader.finish(opens[1].id, 0));
    const auto overflow = reads[1].take();
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().code, TmuxErrorCode::backpressure);
    reader.cancel_client(ClientId{1});
    EXPECT_FALSE(*replacement->take());
    reads.clear();
    replacement->cancel();
    reader.close();
    EXPECT_TRUE(reader.drained());
}

/** @brief Complete real isolated file acquisition only after byte delivery and helper collection.
 */
TEST(SourceFileReader, LocalHelperReadsExactBytesAndCollectsItsChild) {
    SourceDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = directory.path / "source.conf";
    const std::string contents = std::string(70000, 'x') + "\nlast line\n";
    {
        std::ofstream output(path, std::ios::binary);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        ASSERT_TRUE(output);
    }
    SourceFileReader reader{TMUX_CXX_TEST_DAEMON};
    auto read = reader.read_local(path.string());
    ASSERT_TRUE(read);
    const auto completed = complete_local_read(reader, *read);
    ASSERT_TRUE(completed) << completed.error().message;
    EXPECT_EQ(*completed, contents);
    reader.close();
    EXPECT_TRUE(drain_reader(reader));
    auto closed = reader.read_local(path.string());
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
}

/** @brief Retain sourced acquisition and parse failures with their hook facts and independent
 * completion. */
TEST(HookEvents, SourcedFailuresRetainTheirEventFacts) {
    SourceDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto malformed = directory.path / "malformed.conf";
    {
        std::ofstream output(malformed);
        output << "set-buffer 'unterminated\n";
        ASSERT_TRUE(output);
    }
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("original", "/bin/cat");
    ASSERT_TRUE(session);
    auto &queue = ServerCommandQueue::borrow(server);
    ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(queue.empty());
    auto &reader = ServerSourceFiles::borrow(server);
    ASSERT_TRUE(reader.set_helper_executable(TMUX_CXX_TEST_DAEMON));
    const auto table =
        ServerHookTables::for_owner(server, SessionHooks{session->id}, session_hooks::renamed);
    ASSERT_TRUE(table);
    const auto body = commands::CommandList::from_control_text(
        catalogs->stock_commands, "source-file '" + (directory.path / "missing.conf").string() +
                                      "' '" + malformed.string() +
                                      "' ; set-buffer -b after-source retained");
    ASSERT_TRUE(body);
    ASSERT_TRUE((*table)->replace(session_hooks::renamed.name, *body));
    ASSERT_TRUE(server.rename_session(session->id, "committed"));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    while (!queue.empty() || !reader.drained()) {
        reader.advance();
        if (ServerCommandQueue::advance_one(server, catalogs->stock_commands))
            continue;
        if (queue.empty() && reader.drained())
            break;
        const auto routes = reader.readiness_routes();
        ASSERT_FALSE(routes.empty());
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        ASSERT_GT(remaining.count(), 0);
        std::vector<pollfd> descriptors;
        for (const auto &route : routes)
            descriptors.push_back({route.descriptor, route.events, 0});
        ASSERT_GT(
            ::poll(descriptors.data(), descriptors.size(), static_cast<int>(remaining.count())), 0);
        for (std::size_t index = 0; index < routes.size(); ++index)
            if (descriptors[index].revents != 0)
                reader.advance_ready(routes[index].id, descriptors[index].revents);
    }
    const auto marker = server.read_paste_buffer("after-source");
    ASSERT_TRUE(marker);
    EXPECT_EQ(*marker, "retained");
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_TRUE(ServerStartupConfiguration::borrow(server).causes().empty());
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 2U);
    EXPECT_EQ(diagnostics[0].error.code, TmuxErrorCode::not_found);
    EXPECT_EQ(diagnostics[1].error.code, TmuxErrorCode::invalid_argument);
    for (const auto &diagnostic : diagnostics) {
        EXPECT_EQ(diagnostic.invocation.description.name, "session-renamed");
        const auto &subject = std::get<SessionHookSubject>(diagnostic.invocation.subject);
        EXPECT_EQ(subject.id, session->id);
        EXPECT_EQ(subject.name, "committed");
    }
}

/** @brief Cancel an isolated blocking FIFO while another read completes without sharing cleanup. */
TEST(SourceFileReader, PendingLocalReadCancelsWithoutBlockingOtherReads) {
    SourceDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto fifo = directory.path / "pending";
    ASSERT_EQ(::mkfifo(fifo.c_str(), 0600), 0);
    SourceFileReader reader{TMUX_CXX_TEST_DAEMON};
    auto blocked = reader.read_local(fifo.string());
    auto sibling = reader.read_client(ClientId{3}, "sibling.conf");
    ASSERT_TRUE(blocked && sibling);
    const auto opens = reader.pending_client_reads(ClientId{3});
    ASSERT_EQ(opens.size(), 1U);
    ASSERT_TRUE(reader.append(opens.front().id, "sibling"));
    ASSERT_TRUE(reader.finish(opens.front().id, 0));
    const auto completed = sibling->take();
    ASSERT_TRUE(completed && *completed);
    EXPECT_EQ(**completed, "sibling");
    EXPECT_FALSE(*blocked->take());
    blocked->cancel();
    const auto canceled = blocked->take();
    ASSERT_FALSE(canceled);
    EXPECT_EQ(canceled.error().code, TmuxErrorCode::cancelled);
    reader.close();
    EXPECT_TRUE(drain_reader(reader));
}
} // namespace tmux_cxx::configuration
