#pragma once

#include "client/client_action_catalog.hpp"
#include "commands/command_catalog.hpp"
#include "protocol/native/operation_catalog.hpp"

#include <concepts>

namespace tmux_cxx::commands {
/** @brief Select commands whose typed request reader consumes declared parsed arguments. */
template <class StockCommand>
concept ReadsCommandArguments = requires(const CommandArguments &arguments) {
    { StockCommand::read(arguments) } -> std::same_as<Result<typename StockCommand::Request>>;
};
/** @brief Require value-owned, copyable request definitions before commands reach server behavior.
 */
template <class StockCommand>
concept RegisteredCommand =
    std::copy_constructible<typename StockCommand::Request> &&
    requires(CommandInvocation &invocation,
             std::conditional_t<ReadsCommandArguments<StockCommand>, const CommandArguments &,
                                std::span<const std::string>>
                 arguments,
             typename StockCommand::Request request) {
        { StockCommand::description } -> std::convertible_to<CommandDescription>;
        { StockCommand::read(arguments) } -> std::same_as<Result<typename StockCommand::Request>>;
        requires std::same_as<decltype(StockCommand::execute(invocation, std::move(request))),
                              Result<CommandOutcome>> ||
                     std::same_as<decltype(StockCommand::execute(invocation, std::move(request))),
                                  Result<CommandReply>>;
    };

/** @brief Validate stock spellings and typed prerequisites before freezing command lookup. */
class CommandRegistry {
  public:
    /** @brief Register one typed command whose immutable description outlives the resulting
     * catalog. */
    template <RegisteredCommand StockCommand> Result<void> add() {
        if (StockCommand::description.arguments.has_value() !=
                ReadsCommandArguments<StockCommand> ||
            (StockCommand::description.after_hook && !ReadsCommandArguments<StockCommand>))
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument,
                          "command argument declarations do not match its reader"});
        /** @brief Resolve typed request metadata before erasing its repeatable preparation. */
        auto command_adapter = +[](std::span<const std::string> arguments,
                                   std::size_t argument_bytes) -> Result<CommandDefinition> {
            std::shared_ptr<const CommandArguments> parsed_arguments;
            /** @brief Parse declared syntax once before creating the command's typed request. */
            auto request = [&]() -> Result<typename StockCommand::Request> {
                if constexpr (ReadsCommandArguments<StockCommand>) {
                    auto parsed =
                        CommandArguments::parse(*StockCommand::description.arguments, arguments);
                    if (!parsed)
                        return std::unexpected(parsed.error());
                    parsed_arguments = std::make_shared<const CommandArguments>(std::move(*parsed));
                    return StockCommand::read(*parsed_arguments);
                } else {
                    return StockCommand::read(arguments);
                }
            }();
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
            return CommandDefinition{std::string(StockCommand::description.name),
                                     std::vector<std::string>{arguments.begin(), arguments.end()},
                                     argument_bytes,
                                     std::move(preparation),
                                     continuation,
                                     StockCommand::description.output,
                                     StockCommand::description.after_hook,
                                     std::move(parsed_arguments)};
        };
        return add_registration(StockCommand::description, command_adapter);
    }
    /** @brief Consume registrations after every required native operation and client action is
     * available.
     */
    Result<CommandCatalog> freeze(const protocol::native::OperationCatalog &operations,
                                  const ClientActionCatalog &client_actions = {}) &&;

  private:
    /** @brief Retain one canonical command before validating and expanding its spellings. */
    struct Registration {
        CommandDescription description; ///< Borrowed immutable syntax, names, and prerequisites.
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
