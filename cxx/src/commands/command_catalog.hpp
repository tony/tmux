#pragma once

#include "commands/command_definition.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <span>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
class CommandRegistry;

/** @brief Provide immutable stock-command lookup after startup registration succeeds. */
class CommandCatalog {
  public:
    /** @brief Validate one command into a reusable typed definition without retaining argument
     * spans. */
    Result<CommandDefinition> define(std::span<const std::string> arguments) const;
    /** @brief Resolve and parse one command into an independently owned one-shot request. */
    Result<PreparedCommand> prepare(std::span<const std::string> arguments) const;
    /** @brief Prepare and execute one command without command-specific transport branching. */
    Result<CommandReply> invoke(CommandInvocation &invocation,
                                std::span<const std::string> arguments) const;
    /** @brief Copy supported command spellings and aliases for compatibility reports. */
    std::vector<std::string> spellings() const;

  private:
    friend class CommandRegistry;
    /** @brief Erase typed parsing while the returned const factory retains its concrete definition.
     */
    using CommandAdapter = Result<CommandDefinition::Preparation> (*)(std::span<const std::string>);
    /** @brief Pair one supported command spelling with its validated invocation adapter. */
    struct Entry {
        std::string_view name;           ///< Canonical spelling or explicitly registered alias.
        std::string_view canonical_name; ///< Canonical spelling retained for failure context.
        CommandAdapter adapter;          ///< Typed preparation entry point.
        ClientContinuation continuation; ///< Declared successful attachment behavior.
        CommandOutput output;            ///< Declared successful command-stream output.
    };
    /** @brief Adopt validated command entries already sorted by spelling. */
    explicit CommandCatalog(std::vector<Entry> commands);
    std::vector<Entry> commands_; ///< Frozen command entries sorted by spelling.
};
} // namespace tmux_cxx::commands
