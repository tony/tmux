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
    /** @brief Parse the registered startup default without inventing an explicit command spelling.
     */
    Result<CommandDefinition> default_definition() const;
    /** @brief Resolve and parse one command into an independently owned one-shot request. */
    Result<PreparedCommand> prepare(std::span<const std::string> arguments) const;
    /** @brief Prepare and execute one command without command-specific transport branching. */
    Result<CommandReply> invoke(CommandInvocation &invocation,
                                std::span<const std::string> arguments) const;
    /** @brief Copy supported command spellings and aliases for compatibility reports. */
    std::vector<std::string> spellings() const;

  private:
    friend class CommandRegistry;
    /** @brief Erase typed parsing after request-derived delivery metadata has been resolved. */
    using CommandAdapter = Result<CommandDefinition> (*)(std::span<const std::string>, std::size_t);
    /** @brief Pair one supported command spelling with its validated invocation adapter. */
    struct Entry {
        std::string_view name;           ///< Canonical spelling or explicitly registered alias.
        std::string_view canonical_name; ///< Canonical spelling retained for failure context.
        CommandAdapter adapter;          ///< Typed preparation entry point.
    };
    /** @brief Adopt validated command entries already sorted by spelling. */
    explicit CommandCatalog(std::vector<Entry> commands, std::string_view default_command);
    std::vector<Entry> commands_;      ///< Frozen command entries sorted by spelling.
    std::string_view default_command_; ///< Borrowed canonical startup default, absent when empty.
};
} // namespace tmux_cxx::commands
