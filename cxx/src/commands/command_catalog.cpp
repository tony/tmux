#include "commands/command_catalog.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::commands {
CommandCatalog::CommandCatalog(std::vector<Entry> commands) : commands_(std::move(commands)) {}

std::vector<std::string> CommandCatalog::spellings() const {
    std::vector<std::string> spellings;
    spellings.reserve(commands_.size());
    for (const auto &command : commands_) {
        spellings.emplace_back(command.name);
    }
    return spellings;
}

Result<CommandDefinition> CommandCatalog::define(std::span<const std::string> arguments) const {
    if (arguments.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "explicit registered command required"});
    }
    if (arguments.size() > command_group_argument_limit) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command argument count exceeds 1000"});
    }
    std::size_t argument_bytes = 0;
    for (const auto &argument : arguments) {
        if (argument.size() >= command_group_byte_limit - argument_bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "command arguments exceed 64 KiB"});
        argument_bytes += argument.size() + 1;
    }
    auto command = std::ranges::lower_bound(commands_, arguments.front(), {}, &Entry::name);
    if (command == commands_.end() || command->name != arguments.front()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unsupported stock command"});
    }
    auto preparation = command->adapter(arguments.subspan(1));
    if (!preparation) {
        preparation.error().operation = command->canonical_name;
        return std::unexpected(preparation.error());
    }
    return CommandDefinition{std::string(command->canonical_name), argument_bytes,
                             std::move(*preparation), command->continuation, command->output};
}

Result<PreparedCommand> CommandCatalog::prepare(std::span<const std::string> arguments) const {
    auto definition = define(arguments);
    if (!definition)
        return std::unexpected(definition.error());
    return definition->prepare();
}

Result<CommandReply> CommandCatalog::invoke(CommandInvocation &invocation,
                                            std::span<const std::string> arguments) const {
    auto command = prepare(arguments);
    if (!command)
        return std::unexpected(command.error());
    return command->execute(invocation);
}
} // namespace tmux_cxx::commands
