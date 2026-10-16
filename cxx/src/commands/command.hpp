#pragma once

#include "commands/command_completion.hpp"
#include "commands/command_context.hpp"
#include "configuration/source_file_diagnostic.hpp"
#include <tmux_cxx/tmux_error.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace tmux_cxx {
class Server;
/** @brief Parse and execute registered stock tmux commands through typed entity operations. */
namespace commands {
class CommandList;
class CommandCatalog;
class CommandQueue;
inline constexpr std::size_t command_group_argument_limit = 1000;
///< Maximum arguments admitted by one submitted command group.
inline constexpr std::size_t command_group_byte_limit = 64U * 1024U;
///< Maximum submitted text or retained argument bytes in one group.
/** @brief Borrow live server and queue-owned context only for one execution or resumption. */
struct CommandInvocation {
    /** @brief Borrow the server and current context without taking ownership. */
    CommandInvocation(Server &server, CommandContext &context,
                      const CommandCatalog *command_catalog = nullptr) noexcept
        : server(server), context(context), command_catalog(command_catalog) {}
    Server &server;          ///< Server whose entities the command may observe or mutate.
    CommandContext &context; ///< Admission state supplied again on resume.
    const CommandCatalog *command_catalog; ///< Immutable definitions borrowed for this turn only.
    /** @brief Admit independent child commands during queued execution or resumption.
     * @details Admission includes waiting and staged work; rejection leaves existing work intact.
     */
    Result<void> insert(const CommandList &list, CommandContext child_context);
    /** @brief Admit ordered child lists atomically with one context and their original failure
     * groups. */
    Result<void> insert(std::span<const CommandList> lists, CommandContext child_context);
    /** @brief Observe this admission and every descendant during an active queue invocation. */
    Result<CommandCompletion> completion() const;
    /** @brief Admit all sourced-file causes after accepted children without pruning the caller's
     * group. */
    Result<void>
    insert_source_file_diagnostics(std::vector<configuration::SourceFileDiagnostic> diagnostics);

  private:
    friend class CommandQueue;
    CommandQueue *queue_ =
        nullptr; ///< Borrowed insertion owner, present only during queue execution.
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
