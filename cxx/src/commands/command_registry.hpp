#pragma once

#include "commands/command_catalog.hpp"
#include "protocol/native/operation_catalog.hpp"

#include <concepts>

namespace tmux_cxx::commands {
/** @brief Describe a stock command's spellings and every native operation it may invoke. */
struct CommandDescription {
    std::string_view name; ///< Canonical spelling or explicitly registered stock alias.
    std::span<const std::string_view> aliases; ///< Borrowed immutable alternate spellings.
    std::span<const protocol::native::OperationId>
        operations; ///< Borrowed required native identities.
    ClientContinuation continuation = ClientContinuation::unchanged;
    ///< Successful attachment behavior inspected before a group begins execution.
    CommandOutput output = CommandOutput::none;
    ///< Successful command-stream output inspected before a group begins execution.
    bool default_command = false; ///< Select this command for an argument-free stock startup.
};

/** @brief Require value-owned, copyable request definitions before commands reach server behavior.
 */
template <class StockCommand>
concept RegisteredCommand =
    std::copy_constructible<typename StockCommand::Request> &&
    requires(CommandInvocation &invocation, std::span<const std::string> arguments,
             typename StockCommand::Request request) {
        { StockCommand::description } -> std::convertible_to<CommandDescription>;
        { StockCommand::read(arguments) } -> std::same_as<Result<typename StockCommand::Request>>;
        requires std::same_as<decltype(StockCommand::execute(invocation, std::move(request))),
                              Result<CommandOutcome>> ||
                     std::same_as<decltype(StockCommand::execute(invocation, std::move(request))),
                                  Result<CommandReply>>;
    };

/** @brief Validate stock spellings and native references before freezing command lookup. */
class CommandRegistry {
  public:
    /** @brief Register one typed command whose immutable description outlives the resulting
     * catalog. */
    template <RegisteredCommand StockCommand> Result<void> add() {
        /** @brief Resolve typed request metadata before erasing its repeatable preparation. */
        auto command_adapter = +[](std::span<const std::string> arguments,
                                   std::size_t argument_bytes) -> Result<CommandDefinition> {
            auto request = StockCommand::read(arguments);
            if (!request) {
                return std::unexpected(request.error());
            }
            auto continuation = StockCommand::description.continuation;
            if constexpr (requires { StockCommand::continuation(*request); }) {
                static_assert(std::same_as<decltype(StockCommand::continuation(*request)),
                                           ClientContinuation>);
                continuation = StockCommand::continuation(*request);
            }
            if (continuation != ClientContinuation::unchanged &&
                continuation != ClientContinuation::attached)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "undeclared request continuation"});
            CommandDefinition::Preparation preparation{
                /** @brief Copy this immutable request into an independent one-shot execution. */
                [request = std::move(*request)]() -> PreparedCommand::Execution {
                    return PreparedCommand::Execution{
                        /** @brief Execute the owned typed request once and preserve immediate or
                         * pending replies. */
                        [request](CommandInvocation &invocation) mutable -> Result<CommandReply> {
                            auto reply = StockCommand::execute(invocation, std::move(request));
                            if (!reply)
                                return std::unexpected(reply.error());
                            return CommandReply{std::move(*reply)};
                        }};
                }};
            return CommandDefinition{std::string(StockCommand::description.name), argument_bytes,
                                     std::move(preparation), continuation,
                                     StockCommand::description.output};
        };
        return add_registration(StockCommand::description, command_adapter);
    }
    /** @brief Consume registrations after every command's required native operations are available.
     */
    Result<CommandCatalog> freeze(const protocol::native::OperationCatalog &operations) &&;

  private:
    /** @brief Map one declared command spelling to its native requirement and invocation. */
    struct Registration {
        std::string_view name; ///< Canonical spelling or explicitly registered stock alias.
        std::string_view canonical_name; ///< Canonical spelling shared by every registered alias.
        std::span<const protocol::native::OperationId>
            operations; ///< Required native identities validated before freezing.
        CommandCatalog::CommandAdapter adapter; ///< Typed parsing and execution entry point.
    };
    /** @brief Reject duplicate names and aliases atomically before extending the catalog. */
    Result<void> add_registration(CommandDescription description,
                                  CommandCatalog::CommandAdapter adapter);
    std::vector<Registration> registrations_; ///< Mutable startup registrations.
    std::string_view default_command_;        ///< Canonical startup default, absent when empty.
    bool registration_closed_ = false;        ///< Prevent reuse after catalog construction.
};
} // namespace tmux_cxx::commands
