#pragma once

#include "commands/command.hpp"

namespace tmux_cxx::commands {
/** @brief Own one typed request and consume its execution entry point exactly once. */
class PreparedCommand {
  public:
    using Execution = std::move_only_function<Result<CommandReply>(CommandInvocation &)>;
    ///< Type-erased execution retaining only its concrete owned request.
    /** @brief Adopt canonical spelling, argument bounds, declared client behavior, and prepared
     * execution. */
    PreparedCommand(std::string name, std::size_t argument_bytes, Execution execution,
                    ClientContinuation continuation, CommandOutput output)
        : name_(std::move(name)), argument_bytes_(argument_bytes), execution_(std::move(execution)),
          continuation_(continuation), output_(output) {}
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
    /** @brief Report retained argument bytes including each argument's terminator. */
    std::size_t argument_bytes() const noexcept { return argument_bytes_; }
    /** @brief Return the declared successful client attachment transition without executing it. */
    ClientContinuation continuation() const noexcept { return continuation_; }
    /** @brief Return the declared successful output behavior without executing it. */
    CommandOutput output() const noexcept { return output_; }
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
    std::size_t argument_bytes_;      ///< Admission accounting for the original owned arguments.
    Execution execution_;             ///< Concrete request consumed by the first execution call.
    ClientContinuation continuation_; ///< Successful attachment behavior declared by registration.
    CommandOutput output_;            ///< Successful output behavior declared by registration.
};
} // namespace tmux_cxx::commands
