#pragma once

#include "commands/command_definition.hpp"

#include <compare>
#include <cstdint>
#include <memory>
#include <vector>

namespace tmux_cxx::commands {
class CommandCatalog;
/** @brief Identify one parsed failure group across repeated executions within this process. */
struct CommandGroupId {
    std::uint64_t value = 0; ///< Nonzero definition identity; zero denotes no command group.
    /** @brief Compare definition identities independently of their invocation queues. */
    auto operator<=>(const CommandGroupId &) const = default;
};
/** @brief Share immutable typed command definitions validated before any command produces effects.
 */
class CommandList {
  public:
    /** @brief Define quoted control text while preserving literal and separating semicolons. */
    static Result<CommandList> from_control_text(const CommandCatalog &catalog,
                                                 std::string_view text);
    /** @brief Define packed arguments using stock trailing-semicolon and escaped-semicolon rules.
     */
    static Result<CommandList> from_arguments(const CommandCatalog &catalog,
                                              std::span<const std::string> arguments);
    /** @brief Transfer immutable definition ownership without copying its requests. */
    CommandList(CommandList &&) = default;
    /** @brief Replace immutable definitions through ownership transfer. */
    CommandList &operator=(CommandList &&) = default;
    /** @brief Retain the same immutable definitions for independent executions. */
    CommandList(const CommandList &) = default;
    /** @brief Share another list's immutable definitions without copying mutable execution. */
    CommandList &operator=(const CommandList &) = default;
    /** @brief Return the number of reusable commands, or zero after ownership transfer. */
    std::size_t size() const noexcept { return definitions_ ? definitions_->commands.size() : 0; }
    /** @brief Report retained argument bytes including their terminators, or zero after transfer.
     */
    std::size_t argument_bytes() const noexcept {
        return definitions_ ? definitions_->argument_bytes : 0;
    }
    /** @brief Return the retained failure group, or zero for an empty or moved list. */
    CommandGroupId group_id() const noexcept {
        return definitions_ ? definitions_->group : CommandGroupId{};
    }
    /** @brief Reject ordinary-client groups mixing printed output and attachment before effects.
     * @details Legacy clients cannot acknowledge stdout drain before terminal activation. */
    Result<void> require_separate_printing_and_attachment() const {
        bool attached = false;
        bool printing = false;
        if (!definitions_)
            return {};
        for (const auto &command : definitions_->commands) {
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
    /** @brief Retain immutable commands independently of catalog, parser, and execution lifetimes.
     */
    struct Definitions {
        std::vector<CommandDefinition> commands; ///< Validated typed definitions in parse order.
        std::size_t argument_bytes; ///< Whole-list argument accounting for each admitted execution.
        CommandGroupId group;       ///< Failure identity retained across copies and admissions.
    };
    /** @brief Share command definitions after complete group validation succeeds. */
    CommandList(std::vector<CommandDefinition> commands, std::size_t argument_bytes,
                CommandGroupId group)
        : definitions_(std::make_shared<const Definitions>(
              Definitions{std::move(commands), argument_bytes, group})) {}
    /** @brief Define every parsed command and enforce group-wide ownership bounds. */
    static Result<CommandList> from_parsed(const CommandCatalog &catalog,
                                           std::vector<std::vector<std::string>> arguments);
    std::shared_ptr<const Definitions> definitions_; ///< Immutable storage shared by list owners.
};
} // namespace tmux_cxx::commands
