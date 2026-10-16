#include "client/server_endpoint.hpp"
#include "client/server_startup.hpp"
#include "connection/server_socket_lock.hpp"
#include "connection/stock_client_transport.hpp"
#include "connection/stock_command_transport.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <stop_token>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace tmux_cxx {
namespace {
/** @brief Own only this fixture's private socket namespace. */
struct StartupDirectory {
    /** @brief Create a short owned namespace for real Unix socket failures. */
    StartupDirectory() {
        std::string pattern = "/tmp/tc-start-XXXXXX";
        if (const auto *created = ::mkdtemp(pattern.data()))
            path = created;
    }
    /** @brief Remove this fixture's files after every socket descriptor closes. */
    ~StartupDirectory() {
        std::error_code ignored;
        if (!path.empty())
            std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path; ///< Private fixture directory, empty after allocation failure.
};

/** @brief Bind one owned Unix socket without accepting or sending application traffic. */
posix::OwnedFd bind_test_socket(const std::string &path, bool listening) {
    posix::OwnedFd descriptor(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::copy(path.begin(), path.end(), address.sun_path);
    if (descriptor.get() < 0 ||
        ::bind(descriptor.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) <
            0 ||
        (listening && ::listen(descriptor.get(), 4) < 0))
        descriptor.reset();
    return descriptor;
}
} // namespace

/** @brief Endpoint resolution reserves suffix space before any file or directory is created. */
TEST(ServerStartup, EndpointResolutionRejectsIncompleteNamespaces) {
    auto selected = resolve_server_endpoint("relative.sock");
    ASSERT_TRUE(selected);
    EXPECT_EQ(selected->socket_path, "relative.sock");
    EXPECT_EQ(selected->origin, ServerEndpointOrigin::explicit_path);
    EXPECT_FALSE(resolve_server_endpoint(""));
    EXPECT_FALSE(resolve_server_endpoint(std::string(101, 'x')));
    EXPECT_FALSE(resolve_server_endpoint(std::string_view("bad\0path", 8)));
    EXPECT_TRUE(resolve_server_endpoint(std::string(100, 'x')));
    auto fallback = resolve_server_endpoint(std::nullopt);
    ASSERT_TRUE(fallback);
    EXPECT_EQ(fallback->origin, ServerEndpointOrigin::default_path);
    EXPECT_TRUE(
        fallback->socket_path.ends_with("/tmux-cxx-" + std::to_string(::getuid()) + "/default"));
}

/** @brief Missing sockets and refused sockets remain distinct from permission or protocol errors.
 */
TEST(ServerStartup, ConnectAttemptRetainsAbsenceCategory) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket").string();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    auto missing = connection::try_connect_stock_server(path, deadline);
    ASSERT_TRUE(missing);
    ASSERT_TRUE(std::holds_alternative<connection::AbsentServerSocket>(*missing));
    EXPECT_EQ(std::get<connection::AbsentServerSocket>(*missing),
              connection::AbsentServerSocket::missing);
    {
        auto stale = bind_test_socket(path, false);
        ASSERT_GE(stale.get(), 0);
    }
    auto refused = connection::try_connect_stock_server(path, deadline);
    ASSERT_TRUE(refused);
    ASSERT_TRUE(std::holds_alternative<connection::AbsentServerSocket>(*refused));
    EXPECT_EQ(std::get<connection::AbsentServerSocket>(*refused),
              connection::AbsentServerSocket::refused);
}

/** @brief Connecting to an existing endpoint needs neither startup files nor a handshake. */
TEST(ServerStartup, ExistingEndpointDoesNotAcquireStartupLock) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket").string();
    auto listener = bind_test_socket(path, true);
    ASSERT_GE(listener.get(), 0);
    auto connected =
        connect_or_start_server({path}, ServerStartPolicy::if_absent,
                                std::chrono::steady_clock::now() + std::chrono::milliseconds(750));
    ASSERT_TRUE(connected) << connected.error().message;
    EXPECT_GE(connected->get(), 0);
    EXPECT_FALSE(std::filesystem::exists(path + ".lock"));
}

/** @brief Connect-only and pre-cancelled startup requests cannot create lock files or children. */
TEST(ServerStartup, DeniedAndCancelledStartupHaveNoFilesystemEffects) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket").string();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    auto denied = connect_or_start_server({path}, ServerStartPolicy::never, deadline);
    ASSERT_FALSE(denied);
    EXPECT_EQ(denied.error().code, TmuxErrorCode::not_found);
    std::stop_source stop;
    stop.request_stop();
    auto cancelled =
        connect_or_start_server({path}, ServerStartPolicy::if_absent, deadline, stop.get_token());
    ASSERT_FALSE(cancelled);
    EXPECT_EQ(cancelled.error().code, TmuxErrorCode::cancelled);
    EXPECT_TRUE(std::filesystem::is_empty(directory.path));
}

/** @brief Endpoint symlinks and ordinary files cannot be connected, removed, or replaced. */
TEST(ServerStartup, UnsafeEndpointNodesFailBeforeStartup) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto real_path = (directory.path / "real").string();
    const auto path = (directory.path / "socket").string();
    std::ofstream(real_path) << "preserve";
    ASSERT_EQ(::symlink(real_path.c_str(), path.c_str()), 0);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    auto linked = connect_or_start_server({path}, ServerStartPolicy::if_absent, deadline);
    EXPECT_FALSE(linked);
    EXPECT_TRUE(std::filesystem::is_symlink(path));
    EXPECT_TRUE(std::filesystem::exists(real_path));
    EXPECT_FALSE(std::filesystem::exists(path + ".lock"));
    std::filesystem::remove(path);
    std::ofstream(path) << "preserve";
    auto regular = connect_or_start_server({path}, ServerStartPolicy::if_absent, deadline);
    EXPECT_FALSE(regular);
    EXPECT_TRUE(std::filesystem::is_regular_file(path));
    EXPECT_FALSE(std::filesystem::exists(path + ".lock"));
}
/** @brief A live native sibling prevents deleting either stale stock or live native socket nodes.
 */
TEST(ServerStartup, LiveNativeSiblingPreventsStaleReplacement) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket").string();
    {
        auto stale = bind_test_socket(path, false);
        ASSERT_GE(stale.get(), 0);
    }
    auto native_listener = bind_test_socket(path + ".native", true);
    ASSERT_GE(native_listener.get(), 0);
    auto started =
        connect_or_start_server({path}, ServerStartPolicy::if_absent,
                                std::chrono::steady_clock::now() + std::chrono::milliseconds(750));
    EXPECT_FALSE(started);
    EXPECT_TRUE(std::filesystem::is_socket(path));
    EXPECT_TRUE(std::filesystem::is_socket(path + ".native"));
    posix::OwnedFd probe(::accept4(native_listener.get(), nullptr, nullptr, SOCK_NONBLOCK));
    ASSERT_GE(probe.get(), 0);
    std::array<char, 1> bytes{};
    EXPECT_EQ(::recv(probe.get(), bytes.data(), bytes.size(), 0), 0);
}

/** @brief Symlinked and hard-linked startup locks preserve their targets and cannot authorize fork.
 */
TEST(ServerStartup, UnsafeStartupLocksArePreserved) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket").string();
    const auto target = (directory.path / "target").string();
    posix::OwnedFd target_file(::open(target.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600));
    ASSERT_GE(target_file.get(), 0);
    ASSERT_EQ(::symlink(target.c_str(), (path + ".lock").c_str()), 0);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
    EXPECT_FALSE(connect_or_start_server({path}, ServerStartPolicy::if_absent, deadline));
    EXPECT_TRUE(std::filesystem::is_symlink(path + ".lock"));
    std::filesystem::remove(path + ".lock");
    ASSERT_EQ(::link(target.c_str(), (path + ".lock").c_str()), 0);
    EXPECT_FALSE(connect_or_start_server({path}, ServerStartPolicy::if_absent, deadline));
    struct stat identity{};
    ASSERT_EQ(::fstat(target_file.get(), &identity), 0);
    EXPECT_EQ(identity.st_nlink, 2U);
    EXPECT_FALSE(std::filesystem::exists(path));
}
/** @brief Releasing startup ownership unlocks before inherited descriptor references retire. */
TEST(ServerStartup, LockReleasePrecedesDescriptorRetirement) {
    StartupDirectory directory;
    ASSERT_FALSE(directory.path.empty());
    const auto path = (directory.path / "socket.lock").string();
    auto owner = connection::open_server_socket_lock(path);
    auto contender = connection::open_server_socket_lock(path);
    ASSERT_TRUE(owner);
    ASSERT_TRUE(contender);
    ASSERT_EQ(::flock(owner->get(), LOCK_EX | LOCK_NB), 0);
    posix::OwnedFd inherited(::fcntl(owner->get(), F_DUPFD_CLOEXEC, 3));
    ASSERT_GE(inherited.get(), 0);
    ASSERT_LT(::flock(contender->get(), LOCK_EX | LOCK_NB), 0);
    owner->reset();
    EXPECT_EQ(::flock(contender->get(), LOCK_EX | LOCK_NB), 0);
}
/** @brief Invalid command encoding cannot invoke a socket opener that might start a daemon. */
TEST(StockCommandTransport, ValidationPrecedesSocketAdmission) {
    bool opened = false;
    /** @brief Record admission without creating a socket or starting any process. */
    auto opener = [&opened](std::chrono::steady_clock::time_point) -> Result<posix::OwnedFd> {
        opened = true;
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "test endpoint absent"});
    };
    const std::array<std::string, 1> invalid{std::string("bad\0argument", 12)};
    auto rejected = connection::exchange_stock_command(protocol::tmux::modern_profile, "/", invalid,
                                                       std::move(opener));
    EXPECT_FALSE(rejected);
    EXPECT_FALSE(opened);
    /** @brief Retain a valid request's explicit opener failure without changing its classification.
     */
    auto missing = [&opened](std::chrono::steady_clock::time_point) -> Result<posix::OwnedFd> {
        opened = true;
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "test endpoint absent"});
    };
    const std::array<std::string, 1> valid{"list-sessions"};
    auto attempted = connection::exchange_stock_command(protocol::tmux::modern_profile, "/", valid,
                                                        std::move(missing));
    EXPECT_TRUE(opened);
    ASSERT_FALSE(attempted);
    EXPECT_EQ(attempted.error().code, TmuxErrorCode::not_found);
}
} // namespace tmux_cxx
