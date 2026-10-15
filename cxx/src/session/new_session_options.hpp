#pragma once

#include "session/session.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <span>

namespace tmux_cxx {
/** @brief Own validated new-session syntax shared by stock commands and local CLI actions. */
struct NewSessionOptions {
    static constexpr std::string_view syntax = "new-session [-d] [-s name] [--] [command]";
    ///< Shared stock and local CLI creation grammar.
    std::optional<std::string> name; ///< Omission requests the server's next numeric name.
    std::string command = "/bin/sh"; ///< One command executed through the server's shell.
    bool detached = false;           ///< Detached creation requires no terminal route.

    /** @brief Parse supported new-session options without opening sockets or creating processes. */
    static Result<NewSessionOptions> read(std::span<const std::string_view> arguments) {
        NewSessionOptions options;
        std::size_t bytes = 0;
        for (const auto argument : arguments) {
            if (argument.size() >= 64 * 1024 - bytes || argument.find('\0') != argument.npos)
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "new-session arguments exceed bounds"});
            bytes += argument.size() + 1;
        }
        std::size_t position = 0;
        while (position < arguments.size()) {
            const auto argument = arguments[position];
            if (argument == "--") {
                ++position;
                break;
            }
            if (argument == "-d" && !options.detached) {
                options.detached = true;
                ++position;
            } else if (argument == "-s" && !options.name && position + 1 < arguments.size()) {
                options.name = arguments[position + 1];
                position += 2;
            } else if (argument.starts_with('-')) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "expected " + std::string(syntax)});
            } else {
                break;
            }
        }
        if (arguments.size() - position > 1 || (options.name && !valid_session_name(*options.name)))
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "invalid new-session name or extra arguments"});
        if (position < arguments.size())
            options.command = arguments[position];
        if (options.command.empty())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "new-session command must not be empty"});
        return options;
    }
};
} // namespace tmux_cxx
