#include "configuration/source_file_command.hpp"

#include "commands/command_list.hpp"
#include "commands/command_text.hpp"
#include "configuration/server_source_files.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>

namespace tmux_cxx::configuration {
namespace {
constexpr unsigned source_file_depth_limit =
    50; ///< Maximum nested file ancestry admitted by this implementation.
constexpr std::size_t source_file_diagnostic_limit =
    128U * 1024U; ///< Retained acquisition and preparation causes.

/** @brief Own one source invocation's selected files, read lease, child context, and deferred
 * causes. */
struct SourceFileState {
    SourceFileCommand::Request request; ///< Immutable flags and ordered paths for this invocation.
    commands::CommandContext
        child_context;         ///< File-local target state copied at source invocation.
    std::size_t next_path = 0; ///< Next file to start after the current acquisition completes.
    std::optional<SourceFileRead> read; ///< Cancellation lease for the current asynchronous file.
    std::vector<SourceFileDiagnostic> causes; ///< Deferred causes retain their delivery origin.
    std::size_t cause_bytes =
        0; ///< Retained cause strings and terminators within the diagnostic bound.

    /** @brief Retain a source cause, ignoring only missing acquisition paths under quiet mode. */
    Result<void>
    record(TmuxError error,
           SourceFileDiagnosticOrigin origin = SourceFileDiagnosticOrigin::configuration) {
        if (request.quiet && origin == SourceFileDiagnosticOrigin::read &&
            error.code == TmuxErrorCode::not_found)
            return {};
        std::size_t bytes = 0;
        for (const auto text : {std::string_view(error.message), std::string_view(error.operation),
                                std::string_view(error.server_instance)}) {
            if (text.size() >= source_file_diagnostic_limit - bytes)
                return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                                 "source-file diagnostics exceed 128 KiB"});
            bytes += text.size() + 1;
        }
        if (bytes > source_file_diagnostic_limit - cause_bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "source-file diagnostics exceed 128 KiB"});
        causes.push_back({std::move(error), origin});
        cause_bytes += bytes;
        return {};
    }

    /** @brief Resume acquisition, prepare each complete file, then release the head before its
     * children execute. */
    Result<std::optional<commands::CommandOutcome>>
    advance(commands::CommandInvocation &invocation) {
        if (!invocation.command_catalog)
            return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                             "source-file requires a queued command catalog"});
        while (next_path < request.paths.size() || read) {
            if (!read) {
                auto started = ServerSourceFiles::read(invocation.server, invocation.context,
                                                       request.paths[next_path++]);
                if (!started) {
                    if (auto recorded =
                            record(std::move(started.error()), SourceFileDiagnosticOrigin::read);
                        !recorded)
                        return std::unexpected(recorded.error());
                    continue;
                }
                read.emplace(std::move(*started));
            }
            auto contents = read->take();
            if (contents && !*contents)
                return std::optional<commands::CommandOutcome>{};
            read.reset();
            if (!contents) {
                if (auto recorded =
                        record(std::move(contents.error()), SourceFileDiagnosticOrigin::read);
                    !recorded)
                    return std::unexpected(recorded.error());
                continue;
            }
            auto list = commands::CommandList::from_configuration_text(
                *invocation.command_catalog, **contents, request.paths[next_path - 1]);
            if (!list) {
                if (auto recorded = record(std::move(list.error())); !recorded)
                    return std::unexpected(recorded.error());
                continue;
            }
            if (request.parse_only)
                continue;
            if (invocation.context.client) {
                const auto compatibility =
                    invocation.server.stock_client_compatibility(*invocation.context.client);
                if (compatibility &&
                    compatibility->mode == protocol::tmux::ConnectionMode::command) {
                    const auto attaches =
                        std::ranges::any_of(list->entries(),
                                            /** @brief Inspect declared attachment without executing
                                               sourced commands. */
                                            [](const commands::CommandList::Entry &entry) {
                                                return entry.definition.continuation() ==
                                                       commands::ClientContinuation::attached;
                                            });
                    if (attaches) {
                        if (auto recorded =
                                record(TmuxError{TmuxErrorCode::unsupported,
                                                 "ordinary source-file attachment is unsupported"});
                            !recorded)
                            return std::unexpected(recorded.error());
                        continue;
                    }
                }
            }
            if (auto inserted = invocation.insert(*list, child_context); !inserted)
                return std::unexpected(inserted.error());
        }
        if (!causes.empty()) {
            if (auto inserted = invocation.insert_source_file_diagnostics(std::move(causes));
                !inserted)
                return std::unexpected(inserted.error());
            cause_bytes = 0;
        }
        return std::optional{commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
    }
};
} // namespace

Result<SourceFileCommand::Request> SourceFileCommand::read(std::span<const std::string> arguments) {
    Request request;
    bool flags = true;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (flags && argument == "--") {
            flags = false;
            continue;
        }
        if (flags && argument.size() > 1 && argument.front() == '-') {
            for (std::size_t offset = 1; offset < argument.size(); ++offset) {
                switch (argument[offset]) {
                case 'q':
                    request.quiet = true;
                    break;
                case 'n':
                    request.parse_only = true;
                    break;
                case 't':
                    if (offset + 1 < argument.size())
                        request.target = argument.substr(offset + 1);
                    else if (++index < arguments.size())
                        request.target = arguments[index];
                    else
                        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                         "source-file -t requires a target"});
                    offset = argument.size() - 1;
                    break;
                default:
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::unsupported, "unsupported source-file option"});
                }
            }
            continue;
        }
        flags = false;
        if (argument.empty() || argument.size() > commands::command_file_name_byte_limit ||
            argument.find('\0') != argument.npos)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "source-file path is invalid"});
        if (argument.find_first_of("*?[") != argument.npos)
            return std::unexpected(
                TmuxError{TmuxErrorCode::unsupported, "source-file glob expansion is unsupported"});
        request.paths.push_back(argument);
    }
    if (request.paths.empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "source-file requires at least one path"});
    return request;
}

Result<commands::CommandReply> SourceFileCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    if (!invocation.command_catalog)
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "source-file requires a queued command catalog"});
    if (invocation.context.source_depth >= source_file_depth_limit)
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "source-file nesting exceeds 50"});
    auto child = invocation.context;
    ++child.source_depth;
    auto targets = commands::capture_format_targets(invocation);
    if (!targets)
        return std::unexpected(targets.error());
    auto target = commands::resolve_format_target(
        *targets, request.target ? std::optional<std::string_view>{*request.target} : std::nullopt);
    if (target) {
        const auto &context = target->context;
        if (!context.session || !context.window || !context.window_link || !context.pane)
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "source-file target is incomplete"});
        child.current =
            commands::CommandTarget{context.session->session.id, context.window_link->link.id,
                                    context.window->window.id, context.pane->pane.id};
    } else {
        // Tmux's CANFAIL source target clears child defaults without changing the caller.
        child.current.reset();
    }
    auto state = std::make_unique<SourceFileState>(std::move(request), std::move(child));
    auto first = state->advance(invocation);
    if (!first)
        return std::unexpected(first.error());
    if (*first)
        return commands::CommandReply{std::move(**first)};
    /** @brief Resume the owned source read against fresh invocation state without repeating its
     * command. */
    auto resume = [state = std::move(state)](commands::CommandInvocation &current) {
        return state->advance(current);
    };
    return commands::CommandReply{commands::PendingCommand{std::nullopt, std::move(resume)}};
}
} // namespace tmux_cxx::configuration
