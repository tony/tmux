#include "commands/command_list.hpp"

#include "commands/command_catalog.hpp"
#include "commands/command_text.hpp"

#include <atomic>
#include <limits>

namespace tmux_cxx::commands {
namespace {
/** @brief Assign a process-wide definition identity without wrapping into a live or empty group.
 */
Result<CommandGroupId> next_command_group_id() {
    static std::atomic<std::uint64_t> next{1};
    auto value = next.load(std::memory_order_relaxed);
    while (value != std::numeric_limits<std::uint64_t>::max()) {
        if (next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
            return CommandGroupId{value};
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::backpressure, "command group identities exhausted"});
}
} // namespace
Result<CommandList> CommandList::from_parsed(const CommandCatalog &catalog,
                                             std::vector<std::vector<std::string>> arguments) {
    std::vector<Entry> commands;
    std::size_t argument_count = 0;
    std::size_t argument_bytes = 0;
    for (const auto &values : arguments) {
        if (values.size() > command_group_argument_limit - argument_count)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "command group exceeds 1000 arguments"});
        argument_count += values.size();
        auto command = catalog.define(values);
        if (!command)
            return std::unexpected(command.error());
        if (command->argument_bytes() > command_group_byte_limit - argument_bytes)
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "command group arguments exceed 64 KiB"});
        argument_bytes += command->argument_bytes();
        commands.push_back({std::move(*command), {}, {}});
    }
    CommandGroupId group{};
    if (!commands.empty()) {
        auto assigned = next_command_group_id();
        if (!assigned)
            return std::unexpected(assigned.error());
        group = *assigned;
        for (auto &command : commands)
            command.group = group;
    }
    return CommandList{std::move(commands), group};
}

Result<CommandList> CommandList::from_configuration_text(const CommandCatalog &catalog,
                                                         std::string_view text,
                                                         std::string_view filename) {
    if (filename.empty() || filename.size() > command_file_name_byte_limit ||
        filename.find('\0') != filename.npos)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "configuration filename is invalid"});
    auto parsed = parse_configuration_commands(text, filename);
    if (!parsed)
        return std::unexpected(parsed.error());
    auto file = std::make_shared<const std::string>(filename);
    std::vector<Entry> commands;
    commands.reserve(parsed->size());
    std::uint32_t previous_line = 0;
    CommandGroupId group{};
    CommandGroupId common{};
    for (auto &command : *parsed) {
        auto definition = catalog.define(command.arguments);
        if (!definition) {
            auto error = std::move(definition.error());
            error.message = *file + ":" + std::to_string(command.line) + ": " + error.message;
            return std::unexpected(std::move(error));
        }
        if (command.line != previous_line) {
            auto assigned = next_command_group_id();
            if (!assigned)
                return std::unexpected(assigned.error());
            group = *assigned;
            previous_line = command.line;
        }
        if (commands.empty())
            common = group;
        else if (common != group)
            common = {};
        commands.push_back({std::move(*definition), group, {file, command.line}});
    }
    return CommandList{std::move(commands), common};
}

Result<CommandList> CommandList::from_control_text(const CommandCatalog &catalog,
                                                   std::string_view text) {
    auto arguments = parse_command_list(text);
    if (!arguments)
        return std::unexpected(arguments.error());
    return from_parsed(catalog, std::move(*arguments));
}

Result<CommandList> CommandList::from_default(const CommandCatalog &catalog) {
    auto definition = catalog.default_definition();
    if (!definition)
        return std::unexpected(definition.error());
    auto group = next_command_group_id();
    if (!group)
        return std::unexpected(group.error());
    std::vector<Entry> commands;
    commands.push_back({std::move(*definition), *group, {}});
    return CommandList{std::move(commands), *group};
}

Result<CommandList> CommandList::from_command(const CommandCatalog &catalog,
                                              std::span<const std::string> arguments) {
    return from_parsed(catalog, {std::vector<std::string>{arguments.begin(), arguments.end()}});
}

Result<CommandList> CommandList::from_arguments(const CommandCatalog &catalog,
                                                std::span<const std::string> arguments) {
    if (arguments.empty() || arguments.size() > command_group_argument_limit)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "packed group requires 1..1000 arguments"});
    std::size_t bytes = 0;
    for (const auto &argument : arguments) {
        if (argument.size() >= command_group_byte_limit - bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "packed group arguments exceed 64 KiB"});
        bytes += argument.size() + 1;
    }
    std::vector<std::vector<std::string>> commands;
    std::vector<std::string> command;
    for (const auto &value : arguments) {
        std::string argument = value;
        bool separator = false;
        if (argument.ends_with(';')) {
            argument.pop_back();
            if (argument.ends_with('\\')) {
                argument.back() = ';';
            } else {
                separator = true;
            }
        }
        if (!separator || !argument.empty())
            command.push_back(std::move(argument));
        if (separator) {
            if (command.empty())
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "packed group contains an empty command"});
            commands.push_back(std::move(command));
            command.clear();
        }
    }
    if (!command.empty())
        commands.push_back(std::move(command));
    return from_parsed(catalog, std::move(commands));
}
} // namespace tmux_cxx::commands
