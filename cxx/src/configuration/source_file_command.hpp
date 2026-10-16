#pragma once

#include "commands/command_description.hpp"
#include "commands/command_text.hpp"
#include "commands/format_target.hpp"
#include <tmux_cxx/client/operations/read_stock_client_compatibility.hpp>

#include <algorithm>

namespace tmux_cxx::configuration {
/** @brief Declare target capture and the invoking client's stock compatibility query. */
inline constexpr auto source_file_operations() {
    std::array<protocol::native::OperationId, commands::format_target_operations.size() + 1>
        result{};
    std::ranges::copy(commands::format_target_operations, result.begin());
    result.back() = ReadStockClientCompatibility::description.id;
    return result;
}
/** @brief Acquire complete configuration files and insert their prepared commands before the caller
 * continues. */
struct SourceFileCommand {
    /** @brief Retain selected paths and supported source flags independently of parser input. */
    struct Request {
        std::vector<std::string> paths; ///< Files acquired in argument order.
        bool quiet = false; ///< Ignore missing files while preserving other acquisition failures.
        bool parse_only = false; ///< Validate complete files without executing their commands.
        std::optional<std::string> target; ///< Explicit execution target, independent of parsing.
    };
    static constexpr std::array aliases{std::string_view{"source"}}; ///< Stock alternate spelling.
    static constexpr auto operations =
        source_file_operations(); ///< Actual target and policy queries.
    /** @brief Acquisition and admission limits shared with sourced command execution. */
    static constexpr std::array<std::string_view, 2> notes{
        commands::command_text_support,
        "source-file supports literal paths and selected startup configuration; -n parses only and "
        "-q ignores missing files; glob expansion and ordinary sourced attachment are unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "source-file",
        .syntax = "source-file [-qn] [-t target] [--] path ...",
        .aliases = aliases,
        .operations = operations,
        .output = commands::CommandOutput::printed,
        .notes = notes};
    ///< Target queries and possible output from inserted file commands.
    /** @brief Parse literal paths and -n, -q, and -t; reject unsupported source options before
     * acquisition. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Own asynchronous acquisition and fork file execution state without retaining an
     * invocation. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request);
};
} // namespace tmux_cxx::configuration
