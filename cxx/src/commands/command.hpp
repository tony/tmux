#pragma once

#include "commands/command_context.hpp"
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
/** @brief Borrow live server and queue-owned context only for one execution or resumption. */
struct CommandInvocation {
    Server &server;          ///< Server whose entities the command may observe or mutate.
    CommandContext &context; ///< Admission state supplied again on resume.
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

} // namespace commands
} // namespace tmux_cxx
