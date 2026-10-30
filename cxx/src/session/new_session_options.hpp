#pragma once

#include "commands/command_arguments.hpp"
#include "session/session.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx {
/** @brief Own validated new-session syntax shared by stock commands and local CLI actions. */
struct NewSessionOptions {
    static constexpr std::string_view syntax = "new-session [-d] [-s name] [--] [command]";
    ///< Shared stock and local CLI creation grammar.
    static constexpr std::array flags{
        commands::CommandFlag{'d', commands::CommandFlagArgument::none},
        commands::CommandFlag{'s', commands::CommandFlagArgument::required}};
    ///< Detachment and explicit names shared by stock and local creation.
    static constexpr commands::CommandArgumentSyntax argument_syntax{flags, 0, 1};
    ///< One optional shell command following the declared flags.
    std::optional<std::string> name; ///< Omission requests the server's next numeric name.
    std::string command = "/bin/sh"; ///< One command executed through the server's shell.
    bool detached = false;           ///< Detached creation requires no terminal route.

    /** @brief Validate parsed session names and shell commands before any creation effects. */
    static Result<NewSessionOptions> read(const commands::CommandArguments &arguments) {
        NewSessionOptions options;
        if (const auto name = arguments.value('s'))
            options.name = std::string(*name);
        if (!arguments.positional().empty())
            options.command = arguments.positional().front();
        options.detached = arguments.flag('d') != nullptr;
        if (options.name && !valid_session_name(*options.name))
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid new-session name"});
        if (options.command.empty() || options.command.find('\0') != options.command.npos)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid new-session command"});
        return options;
    }

    /** @brief Bound local arguments before parsing the shared stock flags without connection
     * effects. */
    static Result<NewSessionOptions> read(std::span<const std::string_view> arguments) {
        std::size_t bytes = 0;
        for (const auto argument : arguments) {
            if (argument.size() >= 64 * 1024 - bytes || argument.find('\0') != argument.npos)
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "new-session arguments exceed bounds"});
            bytes += argument.size() + 1;
        }
        const std::vector<std::string> owned{arguments.begin(), arguments.end()};
        const auto parsed = commands::CommandArguments::parse(argument_syntax, owned);
        if (!parsed)
            return std::unexpected(parsed.error());
        return read(*parsed);
    }
};
} // namespace tmux_cxx
