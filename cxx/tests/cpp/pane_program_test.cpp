#include "pane/program.hpp"
#include "platform/posix/owned_fd.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace tmux_cxx {
/** @brief A pane program cannot retain unrelated caller descriptors or close the parent's copy. */
TEST(PaneProgram, SpawnClosesUnrelatedInheritedDescriptors) {
    std::array<int, 2> descriptors{-1, -1};
    ASSERT_EQ(::pipe2(descriptors.data(), O_NONBLOCK | O_CLOEXEC), 0);
    posix::OwnedFd reader(descriptors[0]);
    posix::OwnedFd writer(descriptors[1]);
    ASSERT_EQ(::fcntl(writer.get(), F_SETFD, 0), 0);
    Server server;
    ASSERT_TRUE(server.create_session("descriptor-isolation", "exec cat"));
    ASSERT_GE(::fcntl(writer.get(), F_GETFD), 0);
    writer.reset();
    pollfd readiness{reader.get(), POLLIN, 0};
    ASSERT_EQ(::poll(&readiness, 1, 750), 1);
    EXPECT_NE(readiness.revents & POLLHUP, 0);
    std::array<char, 1> bytes{};
    EXPECT_EQ(::read(reader.get(), bytes.data(), bytes.size()), 0);
}

/** @brief Unexpected external child collection relinquishes ownership without inventing an exit
 * status or retaining a signal target. */
TEST(PaneProgram, ExternalReapingRelinquishesOwnership) {
    PaneProgram program;
    const auto child = ::fork();
    ASSERT_GE(child, 0);
    if (child == 0) {
        ::_exit(0);
    }
    ASSERT_TRUE(program.adopt(child));
    int status = 0;
    ASSERT_EQ(::waitpid(child, &status, 0), child);
    program.stop();
    EXPECT_TRUE(program.reaped());
    EXPECT_FALSE(program.wait_status().has_value());
    EXPECT_EQ(program.readiness_descriptor(), -1);
}
} // namespace tmux_cxx
