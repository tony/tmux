#pragma once

#include "commands/command_queue.hpp"

namespace tmux_cxx::configuration {
/** @brief Retain startup selection, its optional initial-client barrier, and bounded clientless
 * failures. */
class StartupConfiguration {
  public:
    /** @brief Select an absolute startup file without IO, or disable loading before execution
     * begins. */
    Result<void> configure(std::optional<std::string> path);
    /** @brief Admit startup once with a clientless context and retain only the original client's
     * barrier. */
    Result<void> begin(commands::CommandQueue &queue, const commands::CommandCatalog &catalog,
                       std::optional<ClientId> initial);
    /** @brief Retain startup failures and release the barrier only after every admitted descendant
     * retires. */
    void observe(const commands::CommandQueueEvent &event);
    /** @brief Report whether startup successfully entered the server queue. */
    bool started() const noexcept { return phase_ == Phase::running || phase_ == Phase::finished; }
    /** @brief Permit commands when startup is disabled or its entire admission has retired. */
    bool finished() const noexcept {
        return phase_ == Phase::disabled || phase_ == Phase::finished;
    }
    /** @brief Hold only the original stock client while server-owned startup work remains pending.
     */
    bool blocks(ClientId client) const noexcept {
        return phase_ == Phase::running && initial_ == client;
    }
    /** @brief Drop a disconnected client's barrier without cancelling startup or selecting a
     * replacement. */
    void disconnect(ClientId client) noexcept;
    /** @brief Retain the original client for completion delivery unless that client disconnected.
     */
    std::optional<ClientId> initial_client() const noexcept { return initial_; }
    /** @brief Borrow the selected absolute path without probing its existence. */
    const std::optional<std::string> &file() const noexcept { return file_; }
    /** @brief Borrow retained failure text independently of any client command outcome. */
    std::span<const std::string> causes() const noexcept { return causes_; }
    /** @brief Report whether retention bounds discarded at least one startup failure. */
    bool causes_truncated() const noexcept { return causes_truncated_; }

  private:
    /** @brief Separate disabled selection, unstarted work, active execution, and final retirement.
     */
    enum class Phase { disabled, selected, running, finished };
    /** @brief Apply count and byte bounds before copying a failure and its runtime source origin.
     */
    void retain_failure(const commands::CommandQueueEvent &event);
    Phase phase_ = Phase::disabled;   ///< Startup execution and initial-client release state.
    std::optional<std::string> file_; ///< Daemon-selected path, absent when startup is disabled.
    std::optional<ClientId>
        initial_; ///< Original stock client, retained after completion until disconnect.
    std::vector<std::string>
        causes_; ///< Bounded diagnostic text retained independently of client output.
    std::size_t cause_bytes_ = 0; ///< Stored failure bytes, including one terminator per cause.
    bool causes_truncated_ =
        false; ///< At least one cause exceeded retained count or byte capacity.
};
} // namespace tmux_cxx::configuration
