#pragma once

#include "commands/command.hpp"
#include "commands/command_arguments.hpp"
#include "hook/hook_description.hpp"

#include <memory>

namespace tmux_cxx::commands {
/** @brief Own one typed request and consume its execution entry point exactly once. */
class PreparedCommand {
  public:
    using Execution = std::move_only_function<Result<CommandReply>(CommandInvocation &)>;
    ///< Type-erased execution retaining only its concrete owned request.
    /** @brief Adopt canonical spelling, shared immutable arguments, and one prepared execution. */
    PreparedCommand(std::string name, std::shared_ptr<const std::vector<std::string>> arguments,
                    Execution execution, ClientContinuation continuation, CommandOutput output,
                    std::optional<HookDescription> after_hook = std::nullopt,
                    std::shared_ptr<const CommandArguments> parsed_arguments = {})
        : name_(std::move(name)), arguments_(std::move(arguments)),
          execution_(std::move(execution)), continuation_(continuation), output_(output),
          after_hook_(after_hook), parsed_arguments_(std::move(parsed_arguments)) {}
    /** @brief Transfer prepared request ownership without copying it. */
    PreparedCommand(PreparedCommand &&) noexcept = default;
    /** @brief Replace prepared request ownership through a move. */
    PreparedCommand &operator=(PreparedCommand &&) noexcept = default;
    /** @brief Prevent copying one-shot prepared requests. */
    PreparedCommand(const PreparedCommand &) = delete;
    /** @brief Prevent assigning duplicate request ownership. */
    PreparedCommand &operator=(const PreparedCommand &) = delete;
    /** @brief Return the canonical stock spelling used for command error context. */
    std::string_view name() const noexcept { return name_; }
    /** @brief Borrow decoded arguments, excluding the command spelling, until this execution is
     * moved, assigned, or destroyed. */
    std::span<const std::string> arguments() const noexcept {
        return arguments_ ? std::span<const std::string>{*arguments_}
                          : std::span<const std::string>{};
    }
    /** @brief Return the declared successful client attachment transition without executing it. */
    ClientContinuation continuation() const noexcept { return continuation_; }
    /** @brief Return the declared successful output behavior without executing it. */
    CommandOutput output() const noexcept { return output_; }
    /** @brief Return the command-owned hook declaration with its static name lifetime. */
    std::optional<HookDescription> after_hook() const noexcept { return after_hook_; }
    /** @brief Retain immutable parsed facts; registered after-hook commands always provide them. */
    std::shared_ptr<const CommandArguments> parsed_arguments() const noexcept {
        return parsed_arguments_;
    }
    /** @brief Consume this request once and preserve canonical context on execution failure. */
    Result<CommandReply> execute(CommandInvocation &invocation) {
        auto execution = std::move(execution_);
        if (!execution)
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "prepared command already executed", name_});
        auto reply = execution(invocation);
        if (!reply)
            reply.error().operation = name_;
        return reply;
    }

  private:
    std::string name_; ///< Canonical spelling independent of parser and catalog lifetimes.
    std::shared_ptr<const std::vector<std::string>> arguments_;
    ///< Exact decoded arguments shared with the immutable definition, surviving its destruction.
    Execution execution_;             ///< Concrete request consumed by the first execution call.
    ClientContinuation continuation_; ///< Successful attachment behavior declared by registration.
    CommandOutput output_;            ///< Successful output behavior declared by registration.
    std::optional<HookDescription> after_hook_; ///< Hook retained after catalog destruction.
    std::shared_ptr<const CommandArguments>
        parsed_arguments_; ///< Parsed facts independent of the consumed typed request.
};
} // namespace tmux_cxx::commands
