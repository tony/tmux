#include "connection/stock_client_transport.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <gtest/gtest.h>
#include <stdexcept>
#include <sys/socket.h>

namespace tmux_cxx::connection {
namespace {
using protocol::Bytes;
using protocol::tmux::StockClientDescriptor;
using protocol::tmux::StockClientFrame;

/** @brief Count process descriptors while each directory traversal owns the same temporary FD. */
std::size_t descriptor_count() {
    const auto directory = std::filesystem::exists("/proc/self/fd") ? "/proc/self/fd" : "/dev/fd";
    return static_cast<std::size_t>(std::distance(std::filesystem::directory_iterator(directory),
                                                  std::filesystem::directory_iterator{}));
}

/** @brief Retain received bytes and own every descriptor delivered through the test socket. */
struct ReceivedTraffic {
    Bytes bytes; ///< Exact socket bytes without protocol interpretation.
    std::vector<posix::OwnedFd> descriptors; ///< Received close obligations adopted immediately.
};

/** @brief Drain immediately readable messages without waiting or losing ancillary descriptors. */
void drain_socket(int socket, ReceivedTraffic &received) {
    for (;;) {
        std::array<std::uint8_t, 8192> bytes{};
        alignas(cmsghdr) std::array<unsigned char, CMSG_SPACE(16 * sizeof(int))> control{};
        iovec vector{bytes.data(), bytes.size()};
        msghdr message{};
        message.msg_iov = &vector;
        message.msg_iovlen = 1;
        message.msg_control = control.data();
        message.msg_controllen = control.size();
        const auto count = ::recvmsg(socket, &message, MSG_CMSG_CLOEXEC);
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return;
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            throw std::runtime_error("transport fixture could not receive socket bytes");
        for (auto *header = CMSG_FIRSTHDR(&message); header != nullptr;
             header = CMSG_NXTHDR(&message, header)) {
            if (header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS)
                throw std::runtime_error("transport fixture received unexpected ancillary data");
            const auto descriptor_bytes = header->cmsg_len - CMSG_LEN(0);
            for (std::size_t offset = 0; offset < descriptor_bytes; offset += sizeof(int)) {
                int descriptor = -1;
                std::memcpy(&descriptor, CMSG_DATA(header) + offset, sizeof(descriptor));
                received.descriptors.emplace_back(descriptor);
            }
        }
        if ((message.msg_flags & (MSG_CTRUNC | MSG_TRUNC)) != 0)
            throw std::runtime_error("transport fixture truncated a received message");
        received.bytes.insert(received.bytes.end(), bytes.begin(), bytes.begin() + count);
    }
}
} // namespace

/** @brief EAGAIN and short writes retain bytes and transfer exactly one borrowed descriptor. */
TEST(StockClientTransport, PartialWritesTransferDescriptorExactlyOnce) {
    const auto initial_descriptors = descriptor_count();
    {
        std::array<int, 2> descriptors{-1, -1};
        ASSERT_EQ(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0,
                               descriptors.data()),
                  0);
        posix::OwnedFd sender(descriptors[0]);
        posix::OwnedFd receiver(descriptors[1]);
        posix::OwnedFd source(::open("/dev/null", O_RDONLY | O_CLOEXEC));
        ASSERT_GE(source.get(), 0);
        const int requested_capacity = 1024;
        ASSERT_EQ(::setsockopt(sender.get(), SOL_SOCKET, SO_SNDBUF, &requested_capacity,
                               sizeof(requested_capacity)),
                  0);
        int actual_capacity = 0;
        socklen_t capacity_size = sizeof(actual_capacity);
        ASSERT_EQ(
            ::getsockopt(sender.get(), SOL_SOCKET, SO_SNDBUF, &actual_capacity, &capacity_size), 0);
        ASSERT_GT(actual_capacity, 0);
        StockClientFrame frame{Bytes(static_cast<std::size_t>(actual_capacity) * 4 + 16384),
                               StockClientDescriptor::standard_input};
        for (std::size_t index = 0; index < frame.bytes.size(); ++index)
            frame.bytes[index] = static_cast<std::uint8_t>((index * 31 + index / 251) % 256);
        StockClientWriteProgress malformed{frame.bytes.size() + 1, false};
        EXPECT_FALSE(advance_stock_client_frame(sender.get(), frame, source.get(), malformed));
        EXPECT_EQ(malformed.bytes_sent, frame.bytes.size() + 1);
        StockClientWriteProgress progress;
        EXPECT_FALSE(advance_stock_client_frame(sender.get(), frame, -1, progress));
        EXPECT_EQ(progress.bytes_sent, 0U);
        EXPECT_FALSE(progress.descriptor_sent);
        StockClientWriteProgress empty_progress;
        const auto empty = advance_stock_client_frame(sender.get(), {}, -1, empty_progress);
        ASSERT_TRUE(empty);
        EXPECT_TRUE(*empty);
        EXPECT_FALSE(empty_progress.descriptor_sent);

        std::size_t padding_bytes = 0;
        for (unsigned turn = 0; turn < 16; ++turn) {
            const auto sent =
                ::send(sender.get(), frame.bytes.data(), frame.bytes.size(), MSG_NOSIGNAL);
            if (sent < 0) {
                ASSERT_TRUE(errno == EAGAIN || errno == EWOULDBLOCK);
                break;
            }
            ASSERT_GT(sent, 0);
            padding_bytes += static_cast<std::size_t>(sent);
        }
        ASSERT_GT(padding_bytes, 0U);
        const auto blocked =
            advance_stock_client_frame(sender.get(), frame, source.get(), progress);
        ASSERT_TRUE(blocked);
        EXPECT_FALSE(*blocked);
        EXPECT_EQ(progress.bytes_sent, 0U);
        EXPECT_FALSE(progress.descriptor_sent);
        ReceivedTraffic padding;
        drain_socket(receiver.get(), padding);
        EXPECT_EQ(padding.bytes.size(), padding_bytes);
        EXPECT_TRUE(padding.descriptors.empty());

        const auto partial =
            advance_stock_client_frame(sender.get(), frame, source.get(), progress);
        ASSERT_TRUE(partial);
        EXPECT_FALSE(*partial);
        ASSERT_GT(progress.bytes_sent, 0U);
        ASSERT_LT(progress.bytes_sent, frame.bytes.size());
        EXPECT_TRUE(progress.descriptor_sent);
        const auto partial_offset = progress.bytes_sent;
        const auto blocked_again =
            advance_stock_client_frame(sender.get(), frame, source.get(), progress);
        ASSERT_TRUE(blocked_again);
        EXPECT_FALSE(*blocked_again);
        EXPECT_EQ(progress.bytes_sent, partial_offset);
        EXPECT_TRUE(progress.descriptor_sent);

        ReceivedTraffic received;
        bool complete = false;
        for (unsigned turn = 0; turn < 128 && !complete; ++turn) {
            drain_socket(receiver.get(), received);
            const auto next =
                advance_stock_client_frame(sender.get(), frame, source.get(), progress);
            ASSERT_TRUE(next);
            complete = *next;
        }
        ASSERT_TRUE(complete);
        drain_socket(receiver.get(), received);
        EXPECT_EQ(progress.bytes_sent, frame.bytes.size());
        EXPECT_EQ(received.bytes, frame.bytes);
        ASSERT_EQ(received.descriptors.size(), 1U);
        const auto transferred_descriptor = received.descriptors.front().get();
        EXPECT_GE(::fcntl(transferred_descriptor, F_GETFD), 0);
        received.descriptors.clear();
        EXPECT_EQ(::fcntl(transferred_descriptor, F_GETFD), -1);
        EXPECT_EQ(errno, EBADF);
        EXPECT_GE(::fcntl(source.get(), F_GETFD), 0);
        EXPECT_EQ(descriptor_count(), initial_descriptors + 3);
        const auto repeated =
            advance_stock_client_frame(sender.get(), frame, source.get(), progress);
        ASSERT_TRUE(repeated);
        EXPECT_TRUE(*repeated);
        drain_socket(receiver.get(), received);
        EXPECT_TRUE(received.descriptors.empty());
        EXPECT_EQ(received.bytes, frame.bytes);
    }
    EXPECT_EQ(descriptor_count(), initial_descriptors);
}
} // namespace tmux_cxx::connection
