#pragma once

#include "configuration/source_file_read.hpp"
#include <tmux_cxx/identity.hpp>

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

namespace tmux_cxx::configuration {
inline constexpr std::size_t source_file_read_limit = 16;
///< Maximum retained acquisitions, including canceled resources awaiting retirement.
inline constexpr std::size_t source_file_byte_limit = 1U << 20;
///< Maximum acquired bytes in one source file before parsing.

/** @brief Transfer one client-routed read request without carrying stock protocol frames. */
struct ClientSourceFileRead {
    SourceFileReadId id; ///< Acquisition identity mapped separately to a protocol stream.
    std::string path;    ///< Owned file label already validated for bounded encoding.
    bool
        standard_input; ///< Request the invoking client's standard input instead of opening a path.
};
/** @brief Borrow readiness for one local helper until the reader next advances. */
struct SourceFileReadiness {
    SourceFileReadId id; ///< Acquisition whose pipe or child exit became ready.
    int descriptor;      ///< Owned nonblocking data pipe or pidfd.
    short events;        ///< Requested poll events for this readiness route.
};
/** @brief Own bounded local helpers and client reads on the daemon's serialized thread. */
class SourceFileReader {
  public:
    /** @brief Configure the executable providing the internal local-reader role, if available. */
    explicit SourceFileReader(std::string helper_executable = {});
    /** @brief Cancel resources and attempt nonblocking collection; successful shutdown must
     * establish retirement. */
    ~SourceFileReader();
    /** @brief Prevent duplicating file acquisition and child-reaping ownership. */
    SourceFileReader(const SourceFileReader &) = delete;
    /** @brief Prevent replacing a live acquisition owner through assignment. */
    SourceFileReader &operator=(const SourceFileReader &) = delete;
    /** @brief Select the executable used for subsequent local reads without probing the filesystem.
     */
    Result<void> set_helper_executable(std::string executable);
    /** @brief Spawn an isolated local acquisition after bounded resource and path validation. */
    Result<SourceFileRead> read_local(std::string path);
    /** @brief Admit one client-owned read without opening files or encoding protocol frames. */
    Result<SourceFileRead> read_client(ClientId client, std::string path,
                                       bool standard_input = false);
    /** @brief Transfer each pending client OPEN once, up to the caller's remaining stream capacity.
     */
    std::vector<ClientSourceFileRead>
    pending_client_reads(ClientId client, std::size_t max_count = source_file_read_limit);
    /** @brief Report whether acquisition stopped or its retired identity needs no further input. */
    bool cancelled(SourceFileReadId id) const noexcept;
    /** @brief Append bounded client bytes while preserving the first terminal acquisition error. */
    Result<void> append(SourceFileReadId id, std::string_view bytes);
    /** @brief Complete a client read with errno, preserving any earlier cancellation or overflow.
     */
    Result<void> finish(SourceFileReadId id, int error);
    /** @brief Close only this client's reads and retire their remote transport ownership. */
    void cancel_client(ClientId client) noexcept;
    /** @brief Retire canceled resources and collect exited helpers without waiting. */
    void advance() noexcept;
    /** @brief Copy readiness descriptors for current local pipe data and owned child exits. */
    std::vector<SourceFileReadiness> readiness_routes() const;
    /** @brief Consume bounded ready helper bytes and collect only its owned child without waiting.
     */
    void advance_ready(SourceFileReadId id, short events) noexcept;
    /** @brief Deny admission, close client reads, and request termination of owned local helpers.
     */
    void close() noexcept;
    /** @brief Report whether every acquisition and owned helper resource has retired. */
    bool drained() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_; ///< Exclusive resource owner, independent of lease lifetimes.
};

/** @brief Read one local file in the isolated executable role and report bounded bytes plus errno.
 */
int run_source_file_read_helper(int descriptor, std::string_view path) noexcept;
} // namespace tmux_cxx::configuration
