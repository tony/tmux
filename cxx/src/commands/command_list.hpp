#pragma once

#include "commands/command.hpp"

#include <deque>
#include <vector>

namespace tmux_cxx::commands {
class CommandCatalog;
/** @brief Own a fully prepared command group before any command can produce effects. */
class CommandList {
  public:
    /** @brief Prepare quoted control text while preserving literal and separating semicolons. */
    static Result<CommandList> from_control_text(const CommandCatalog &catalog,
                                                 std::string_view text);
    /** @brief Prepare packed arguments using stock trailing-semicolon and escaped-semicolon rules.
     */
    static Result<CommandList> from_arguments(const CommandCatalog &catalog,
                                              std::span<const std::string> arguments);
    /** @brief Transfer the prepared group without copying its requests. */
    CommandList(CommandList &&) = default;
    /** @brief Replace a prepared group through exclusive ownership transfer. */
    CommandList &operator=(CommandList &&) = default;
    /** @brief Prevent copying prepared requests across command groups. */
    CommandList(const CommandList &) = delete;
    /** @brief Prevent assigning duplicate prepared group ownership. */
    CommandList &operator=(const CommandList &) = delete;
    /** @brief Return the number of prepared commands in this group. */
    std::size_t size() const noexcept { return commands_.size(); }
    /** @brief Report this group's retained arguments including their terminators. */
    std::size_t argument_bytes() const noexcept { return argument_bytes_; }
    /** @brief Reject ordinary-client groups mixing printed output and attachment before effects.
     * @details Legacy clients cannot acknowledge stdout drain before terminal activation. */
    Result<void> require_separate_printing_and_attachment() const {
        bool attached = false;
        bool printing = false;
        for (const auto &command : commands_) {
            attached = attached || command.continuation() == ClientContinuation::attached;
            printing = printing || command.output() == CommandOutput::printed;
            if (attached && printing)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::unsupported,
                              "ordinary-client printing and attachment require separate groups",
                              std::string(command.name())});
        }
        return {};
    }

  private:
    friend class CommandQueue;
    /** @brief Adopt prepared commands after complete group validation succeeds. */
    CommandList(std::deque<Command> commands, std::size_t argument_bytes)
        : commands_(std::move(commands)), argument_bytes_(argument_bytes) {}
    /** @brief Prepare every parsed command and enforce group-wide ownership bounds. */
    static Result<CommandList> prepare(const CommandCatalog &catalog,
                                       std::vector<std::vector<std::string>> arguments);
    std::deque<Command> commands_; ///< Prepared requests retired from the front in execution order.
    std::size_t argument_bytes_;   ///< Whole-group retained argument bytes at admission.
};
} // namespace tmux_cxx::commands
