#include "pane/pane_exit.hpp"
#include "pane/pane_output_reader.hpp"
#include "platform/posix/owned_fd.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <gtest/gtest.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace tmux_cxx {
namespace {
/** @brief Adopt only this fixture's orphaned descendant and restore the prior reparenting policy.
 */
struct ScopedSubreaper {
    int previous = -1;    ///< Existing process policy, retained before any child is created.
    bool enabled = false; ///< Adoption was established for this serial native test.
    /** @brief Preserve the caller's policy before enabling descendant collection. */
    ScopedSubreaper() {
        enabled = ::prctl(PR_GET_CHILD_SUBREAPER, &previous) == 0 &&
                  (previous != 0 || ::prctl(PR_SET_CHILD_SUBREAPER, 1) == 0);
    }
    /** @brief Restore the original policy after the fixture has collected its descendants. */
    ~ScopedSubreaper() {
        if (previous >= 0)
            (void)::prctl(PR_SET_CHILD_SUBREAPER, previous);
    }
};

/** @brief Await descriptor readiness once without sleeps or unbounded process waits. */
bool readable(int descriptor, int timeout = 500) {
    pollfd readiness{descriptor, POLLIN, 0};
    return ::poll(&readiness, 1, timeout) == 1 && (readiness.revents & POLLIN) != 0;
}

/** @brief Own the private gates, descendant pidfd, server, and exact-child collection together. */
struct HeldSlaveFixture {
    ScopedSubreaper subreaper;  ///< Outlive the server and its adopted descendant.
    Server server;              ///< Own only programs created by this test.
    std::filesystem::path path; ///< Private FIFO namespace, never shared with another test.
    posix::OwnedFd report;      ///< Read the descendant identity while its parent remains gated.
    posix::OwnedFd parent_gate; ///< Release or abort the direct pane child after ownership exists.
    posix::OwnedFd child_gate;  ///< Keep the descendant alive independently of terminal EOF.
    posix::OwnedFd descendant;  ///< Stable signal and exit-readiness identity for the descendant.
    pid_t descendant_pid = -1;  ///< Exact adopted child to collect; never used for signalling.
    int parent_exit = -1;       ///< Borrowed direct-child pidfd until server collection.
    bool started = false;       ///< A pane child may be waiting to report its descendant.
    bool parent_released = false; ///< The descendant may already be adopted by this test.
    bool collected = false;       ///< Successful cleanup must never collect the same child twice.

    /** @brief Create private filesystem rendezvous instead of inheriting test descriptors. */
    HeldSlaveFixture() {
        auto pattern =
            (std::filesystem::path(TMUX_CXX_TEST_DIRECTORY) / "tmux-cxx-pane-exit-XXXXXX").string();
        if (const auto *created = ::mkdtemp(pattern.data()))
            path = created;
        if (path.empty())
            return;
        for (const auto *name : {"report", "parent", "child"}) {
            if (::mkfifo((path / name).c_str(), 0600) < 0)
                return;
        }
        report.reset(::open((path / "report").c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC));
        parent_gate.reset(::open((path / "parent").c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC));
        child_gate.reset(::open((path / "child").c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC));
    }
    /** @brief Release every gate, collect owned children, and remove only this private namespace.
     */
    ~HeldSlaveFixture() {
        EXPECT_TRUE(finish());
        std::error_code ignored;
        if (!path.empty())
            std::filesystem::remove_all(path, ignored);
    }
    /** @brief Require complete fixture setup before launching any pane program. */
    bool ready() const {
        return subreaper.enabled && report.get() >= 0 && parent_gate.get() >= 0 &&
               child_gate.get() >= 0;
    }
    /** @brief Gate parent exit until the test adopts its live background child's pidfd. */
    std::string command() const {
        return "trap '' HUP; /bin/sh -c 'IFS= read -r release < \"" + (path / "child").string() +
               "\"' & child=$!; printf '%s\\n' \"$child\" > '" + (path / "report").string() +
               "'; IFS= read -r action < '" + (path / "parent").string() +
               "'; if [ \"$action\" = go ]; then printf 'direct-exited\\n'; exit 7; fi; "
               "kill -TERM \"$child\"; wait \"$child\"; exit 0";
    }
    /** @brief Capture the still-gated descendant before its direct parent can exit. */
    bool adopt_descendant() {
        if (!readable(report.get()))
            return false;
        std::array<char, 32> bytes{};
        const auto count = ::read(report.get(), bytes.data(), bytes.size());
        if (count <= 1 || bytes[static_cast<std::size_t>(count - 1)] != '\n')
            return false;
        const auto parsed = std::from_chars(bytes.data(), bytes.data() + count - 1, descendant_pid);
        if (parsed.ec != std::errc{} || parsed.ptr != bytes.data() + count - 1 ||
            descendant_pid <= 0)
            return false;
        descendant.reset(static_cast<int>(::syscall(SYS_pidfd_open, descendant_pid, 0)));
        return descendant.get() >= 0;
    }
    /** @brief Abort an unreleased parent or terminate and collect the exact adopted descendant. */
    bool finish() {
        if (collected)
            return true;
        bool clean = true;
        if (!parent_released && started) {
            if (descendant.get() < 0)
                (void)adopt_descendant();
            clean = ::write(parent_gate.get(), "abort\n", 6) == 6;
        }
        if (child_gate.get() >= 0)
            (void)::write(child_gate.get(), "done\n", 5);
        if (descendant.get() >= 0)
            (void)::syscall(SYS_pidfd_send_signal, descendant.get(), SIGKILL, nullptr, 0);
        if (!parent_released && parent_exit >= 0)
            clean = readable(parent_exit) && clean;
        const auto stopped = server.shutdown();
        clean = stopped.has_value() && clean;
        if (descendant.get() >= 0) {
            if (!readable(descendant.get()))
                return false;
            int status = 0;
            pid_t child;
            do {
                child = ::waitpid(descendant_pid, &status, WNOHANG);
            } while (child < 0 && errno == EINTR);
            if (child != descendant_pid && (parent_released || child != -1 || errno != ECHILD))
                return false;
        }
        collected = true;
        return clean;
    }
};
} // namespace

/** @brief A collected direct child retires at an empty drain boundary while its descendant holds
 * the slave. */
TEST(PaneExit, ExitedChildDoesNotWaitForSlaveEof) {
    HeldSlaveFixture fixture;
    ASSERT_TRUE(fixture.ready());
    auto &server = fixture.server;
    const auto sentinel = server.create_session("sentinel", "/bin/cat");
    ASSERT_TRUE(sentinel);
    const auto sentinel_descriptors = server.pane_program_readiness_descriptors();
    const auto session = server.create_session("held-slave", fixture.command());
    fixture.started = session.has_value();
    ASSERT_TRUE(session);
    const auto exits = server.pane_program_readiness_descriptors();
    ASSERT_EQ(exits.size(), sentinel_descriptors.size() + 1);
    const auto direct = std::ranges::find_if(
        exits, /** @brief Identify this pane's direct child without retaining a numeric PID. */
        [&](int descriptor) {
            return std::ranges::find(sentinel_descriptors, descriptor) ==
                   sentinel_descriptors.end();
        });
    ASSERT_NE(direct, exits.end());
    fixture.parent_exit = *direct;
    ASSERT_TRUE(fixture.adopt_descendant());
    ASSERT_EQ(::write(fixture.parent_gate.get(), "go\n", 3), 3);
    fixture.parent_released = true;
    ASSERT_TRUE(readable(fixture.parent_exit));
    server.reap_pane_programs();
    fixture.parent_exit = -1;
    ASSERT_EQ(server.pane_program_readiness_descriptors().size(), sentinel_descriptors.size());
    const auto ptys = server.pane_pty_descriptors();
    const auto held = std::ranges::find(ptys, session->pane, &std::pair<PaneId, int>::first);
    ASSERT_NE(held, ptys.end());
    pollfd slave_held{held->second, POLLIN, 0};
    ASSERT_EQ(::poll(&slave_held, 1, 0), 1);
    EXPECT_EQ(slave_held.revents & POLLHUP, 0);
    EXPECT_FALSE(readable(fixture.descendant.get(), 0));
    EXPECT_FALSE(PaneExit::output_drained(server, session->pane));
    EXPECT_TRUE(PaneExit::has_runnable_work(server));

    const auto ready = PaneExit::collect_ready(server);

    ASSERT_TRUE(ready);
    ASSERT_EQ(ready->size(), 1U);
    const auto &tail = ready->front();
    EXPECT_EQ(tail.pane, session->pane);
    EXPECT_TRUE(PaneExit::output_drained(server, session->pane));
    const auto output = PaneOutputReader::read(server, {tail.server_instance, tail.pane, 0});
    ASSERT_TRUE(output);
    EXPECT_NE(output->bytes.find("direct-exited\r\n"), std::string::npos);
    EXPECT_EQ(output->next.offset, tail.offset);
    ASSERT_EQ(server.sessions().size(), 2U);
    EXPECT_FALSE(readable(fixture.descendant.get(), 0));

    ASSERT_TRUE(PaneExit::commit_ready(server, tail));

    const auto retired = server.pane_status(session->pane);
    ASSERT_FALSE(retired);
    EXPECT_EQ(retired.error().code, TmuxErrorCode::not_found);
    const auto remaining = server.sessions();
    ASSERT_EQ(remaining.size(), 1U);
    EXPECT_EQ(remaining.front().id, sentinel->id);
    EXPECT_TRUE(server.pane_status(sentinel->pane));
    EXPECT_FALSE(readable(fixture.descendant.get(), 0));
    ASSERT_TRUE(fixture.finish());
}
} // namespace tmux_cxx
