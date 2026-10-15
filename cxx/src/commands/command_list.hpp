#pragma once

#include "commands/command_definition.hpp"
#include "commands/command_location.hpp"

#include <compare>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Execution and failure-group guarantees shared by command admissions. */
inline constexpr std::string_view command_list_support =
    "command groups prepare registered syntax before effects; targets resolve when commands fire; "
    "runtime errors skip the failing group's remaining commands without rollback";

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
    /** @brief Pair one reusable definition with its retained failure identity and diagnostic
     * origin.
     */
    struct Entry {
        CommandDefinition definition; ///< Validated typed command independent of execution state.
        CommandGroupId group;     ///< Failure identity shared by commands on the same logical line.
        CommandLocation location; ///< Owned file origin, absent for control and packed input.
    };
    /** @brief Define quoted control text while preserving literal and separating semicolons. */
    static Result<CommandList> from_control_text(const CommandCatalog &catalog,
                                                 std::string_view text);
    /** @brief Define packed arguments using stock trailing-semicolon and escaped-semicolon rules.
     */
    static Result<CommandList> from_arguments(const CommandCatalog &catalog,
                                              std::span<const std::string> arguments);
    /** @brief Define the registered startup default as an independently executable command group.
     */
    static Result<CommandList> from_default(const CommandCatalog &catalog);
    /** @brief Prepare a whole literal configuration file before publishing any executable commands.
     * @details Unsupported expansion and structured grammar reject the complete file.
     * Each command retains the catalog's 1000-argument and 64-KiB bounds. */
    static Result<CommandList> from_configuration_text(const CommandCatalog &catalog,
                                                       std::string_view text,
                                                       std::string_view filename);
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
    /** @brief Borrow immutable definitions and source metadata for this retained list. */
    std::span<const Entry> entries() const noexcept {
        return definitions_ ? std::span<const Entry>{definitions_->commands}
                            : std::span<const Entry>{};
    }
    /** @brief Return a common failure group, or zero for empty, moved, or mixed-group lists. */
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
        for (const auto &entry : definitions_->commands) {
            const auto &command = entry.definition;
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
        std::vector<Entry> commands; ///< Validated definitions with per-command group and location.
        std::size_t argument_bytes; ///< Whole-list argument accounting for each admitted execution.
        CommandGroupId group;       ///< Common retained group, or zero when entries use several.
    };
    /** @brief Share command definitions after complete group validation succeeds. */
    CommandList(std::vector<Entry> commands, std::size_t argument_bytes, CommandGroupId group)
        : definitions_(std::make_shared<const Definitions>(
              Definitions{std::move(commands), argument_bytes, group})) {}
    /** @brief Define every parsed command and enforce group-wide ownership bounds. */
    static Result<CommandList> from_parsed(const CommandCatalog &catalog,
                                           std::vector<std::vector<std::string>> arguments);
    std::shared_ptr<const Definitions> definitions_; ///< Immutable storage shared by list owners.
};
} // namespace tmux_cxx::commands
