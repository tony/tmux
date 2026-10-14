#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace tmux_cxx {
class Server;
/** @brief Parse and execute registered stock tmux commands through typed entity operations. */
namespace commands {
inline constexpr std::size_t command_group_argument_limit = 1000;
///< Maximum arguments admitted by one submitted command group.
inline constexpr std::size_t command_group_byte_limit = 64U * 1024U;
///< Maximum submitted text or retained argument bytes in one group.
/** @brief Provide one stock command with its live server and invoking tmux client identity. */
struct CommandInvocation {
    Server &server;  ///< Server whose entities the command may observe or mutate.
    ClientId client; ///< Connection-lifetime client that invoked this command.
};

/** @brief State what the invoking client does after a command succeeds. */
enum class ClientContinuation {
    unchanged, ///< Leave attachment unchanged; queue completion determines command-client exit.
    attached   ///< Keep the identified ordinary client attached to its selected session.
};

/** @brief Declare whether a stock command produces ordinary command-stream output. */
enum class CommandOutput {
    none,   ///< Produce no successful command-stream text.
    printed ///< May print command-owned text after successful execution.
};

/** @brief Carry command-owned display text and the invoking client's next lifecycle state. */
struct CommandOutcome {
    std::string output;              ///< Text delivered through the stock command-output stream.
    ClientContinuation continuation; ///< Client lifecycle selected by the typed command.
};

using CommandClock = std::chrono::steady_clock; ///< Monotonic command scheduling clock.

/** @brief Retain one operation-owned suspension without repeating its command invocation. */
struct PendingCommand {
    std::optional<CommandClock::time_point> deadline; ///< Optional operation-owned wake deadline.
    std::move_only_function<Result<std::optional<CommandOutcome>>(CommandInvocation &)> resume;
    ///< Resume against current server and client state; empty success remains suspended.
};

using CommandReply = std::variant<CommandOutcome, PendingCommand>;
///< Immediate command completion or a move-owned operation continuation.

/** @brief Own one prepared typed request and consume its execution entry point exactly once. */
class Command {
  public:
    using Execution = std::move_only_function<Result<CommandReply>(CommandInvocation &)>;
    ///< Type-erased execution retaining only its concrete owned request.
    /** @brief Adopt canonical spelling, argument bounds, declared client behavior, and prepared
     * execution. */
    Command(std::string name, std::size_t argument_bytes, Execution execution,
            ClientContinuation continuation, CommandOutput output)
        : name_(std::move(name)), argument_bytes_(argument_bytes), execution_(std::move(execution)),
          continuation_(continuation), output_(output) {}
    /** @brief Transfer prepared request ownership without copying it. */
    Command(Command &&) noexcept = default;
    /** @brief Replace prepared request ownership through a move. */
    Command &operator=(Command &&) noexcept = default;
    /** @brief Prevent copying one-shot prepared requests. */
    Command(const Command &) = delete;
    /** @brief Prevent assigning duplicate request ownership. */
    Command &operator=(const Command &) = delete;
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
} // namespace commands
} // namespace tmux_cxx
