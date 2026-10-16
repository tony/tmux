#include "client/operations/display_message_command.hpp"

#include "commands/tmux_format.hpp"

#include <array>
#include <ctime>

namespace tmux_cxx {
namespace {
constexpr std::string_view display_template =
    "[#{session_name}] #{window_index}:#{window_name}, current pane #{pane_index} "
    "- (%H:%M %d-%b-%y)"; ///< Upstream printed message with invocation-time local clock expansion.

/** @brief Expand invocation-time strftime directives before compiling tmux fields, keeping
 * substituted pane identities literal. */
Result<std::string> expand_display_time(std::string_view expression) {
    if (expression.empty())
        return std::string{};
    if (expression.find('%') == expression.npos)
        return std::string(expression);
    const auto now = std::time(nullptr);
    std::tm local{};
    if (::localtime_r(&now, &local) == nullptr) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "cannot obtain display-message local time"});
    }
    std::array<char, 65537> expanded{};
    const std::string input(expression);
    const auto size = std::strftime(expanded.data(), expanded.size(), input.c_str(), &local);
    if (size == 0) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "display-message time expansion exceeds format bounds"});
    }
    return std::string(expanded.data(), size);
}
} // namespace

Result<DisplayMessageCommand::Request>
DisplayMessageCommand::read(std::span<const std::string> arguments) {
    using Flag = commands::FormatCommandFlag;
    auto request = commands::read_format_command_options(
        arguments,
        commands::format_flag_mask(Flag::all) | commands::format_flag_mask(Flag::target) |
            commands::format_flag_mask(Flag::expression) | commands::format_flag_mask(Flag::print) |
            commands::format_flag_mask(Flag::literal),
        true);
    if (request && !request->has(Flag::print) && !request->has(Flag::all)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "display-message status messages are unsupported; use -p or -a"});
    }
    return request;
}

Result<commands::CommandOutcome>
DisplayMessageCommand::execute(commands::CommandInvocation &invocation, Request request) {
    using Flag = commands::FormatCommandFlag;
    const auto expression = request.expression ? std::string_view(*request.expression)
                            : request.message  ? std::string_view(*request.message)
                                               : display_template;
    std::optional<commands::TmuxFormat> format;
    if (!request.has(Flag::all) && !request.has(Flag::literal)) {
        auto timed = expand_display_time(expression);
        if (!timed)
            return std::unexpected(timed.error());
        auto compiled = commands::TmuxFormat::compile(*timed);
        if (!compiled)
            return std::unexpected(compiled.error());
        format.emplace(std::move(*compiled));
    }
    auto targets = commands::capture_format_targets(invocation);
    if (!targets)
        return std::unexpected(targets.error());
    auto target = commands::resolve_format_target(
        *targets, request.target ? std::optional<std::string_view>{*request.target} : std::nullopt);
    commands::TmuxFormatContext context;
    if (target) {
        context = std::move(target->context);
    } else if (target.error().code != TmuxErrorCode::not_found) {
        return std::unexpected(target.error());
    }
    context.hook = invocation.context.hook;
    std::string output;
    if (request.has(Flag::all)) {
        for (const auto &[name, value] : commands::TmuxFormat::fields(context)) {
            const auto line = std::string(name) + "=" + commands::format_value_text(value) + "\n";
            if (auto appended = commands::append_command_output(output, line); !appended) {
                return std::unexpected(appended.error());
            }
        }
    } else if (request.has(Flag::literal)) {
        if (auto appended = commands::append_command_output(output, std::string(expression) + "\n");
            !appended) {
            return std::unexpected(appended.error());
        }
    } else {
        auto expanded = format->expand(context);
        if (!expanded)
            return std::unexpected(expanded.error());
        if (auto appended = commands::append_command_output(output, *expanded + "\n"); !appended) {
            return std::unexpected(appended.error());
        }
    }
    return commands::CommandOutcome{std::move(output), commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
