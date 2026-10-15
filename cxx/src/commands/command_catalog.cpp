#include "commands/command_catalog.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace tmux_cxx::commands {
CommandCatalog::CommandCatalog(std::vector<Entry> commands,
                               std::vector<CommandDescription> descriptions,
                               std::string_view default_command)
    : commands_(std::move(commands)), descriptions_(std::move(descriptions)),
      default_command_(default_command) {}

std::span<const CommandDescription> CommandCatalog::descriptions() const { return descriptions_; }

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
    auto definition = command->adapter(arguments.subspan(1), argument_bytes);
    if (!definition)
        definition.error().operation = command->canonical_name;
    return definition;
}

Result<PreparedCommand> CommandCatalog::prepare(std::span<const std::string> arguments) const {
    auto definition = define(arguments);
    if (!definition)
        return std::unexpected(definition.error());
    return definition->prepare();
}

Result<CommandDefinition> CommandCatalog::default_definition() const {
    if (default_command_.empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "no stock startup default is registered"});
    const std::array arguments{std::string(default_command_)};
    return define(arguments);
}

Result<CommandReply> CommandCatalog::invoke(CommandInvocation &invocation,
                                            std::span<const std::string> arguments) const {
    auto command = prepare(arguments);
    if (!command)
        return std::unexpected(command.error());
    return command->execute(invocation);
}
} // namespace tmux_cxx::commands
