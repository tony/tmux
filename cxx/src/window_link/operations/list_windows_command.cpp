#include "window_link/operations/list_windows_command.hpp"

#include "commands/tmux_format.hpp"

namespace tmux_cxx {
namespace {
constexpr std::string_view session_template =
    "#{window_index}: #{window_name}#{window_raw_flags} (#{window_panes} panes) "
    "[#{window_width}x#{window_height}] [layout #{window_layout}] #{window_id}"
    "#{?window_active, (active),}"; ///< Upstream membership listing including complete layout.
constexpr std::string_view server_template =
    "#{session_name}:#{window_index}: #{window_name}#{window_raw_flags} "
    "(#{window_panes} panes) [#{window_width}x#{window_height}] ";
///< Upstream server listing preserves its trailing space and repeats linked windows.
} // namespace

Result<ListWindowsCommand::Request>
ListWindowsCommand::read(const commands::CommandArguments &arguments) {
    return commands::read_format_command_options(arguments);
}

Result<commands::CommandOutcome>
ListWindowsCommand::execute(commands::CommandInvocation &invocation, Request request) {
    using Flag = commands::FormatCommandFlag;
    const bool all = request.has(Flag::all);
    auto format =
        commands::TmuxFormat::compile(request.expression ? std::string_view(*request.expression)
                                      : all              ? server_template
                                                         : session_template);
    if (!format)
        return std::unexpected(format.error());
    std::optional<commands::TmuxFormat> filter;
    if (request.filter) {
        auto compiled = commands::TmuxFormat::compile(*request.filter);
        if (!compiled)
            return std::unexpected(compiled.error());
        filter.emplace(std::move(*compiled));
    }
    auto targets = commands::capture_format_targets(invocation);
    if (!targets)
        return std::unexpected(targets.error());
    const auto selected = commands::resolve_format_target(
        *targets, request.target ? std::optional<std::string_view>{*request.target} : std::nullopt);
    if (!selected)
        return std::unexpected(selected.error());
    const auto hook_target = selected->command_target();
    std::string output;
    for (const auto &session : targets->sessions) {
        if (!all && session.values.session.id != hook_target.session)
            continue;
        std::uint64_t ordinal = 0;
        for (const auto &link : session.links) {
            auto window = commands::capture_format_window(*targets, session, link);
            if (!window)
                return std::unexpected(window.error());
            window->context.line = ordinal++;
            if (filter) {
                auto predicate = filter->expand(window->context);
                if (!predicate)
                    return std::unexpected(predicate.error());
                if (!commands::TmuxFormat::truth(*predicate))
                    continue;
            }
            auto line = format->expand(window->context);
            if (!line)
                return std::unexpected(line.error());
            if (auto appended = commands::append_command_output(output, *line + "\n"); !appended) {
                return std::unexpected(appended.error());
            }
        }
    }
    invocation.after_hook_targets = commands::AfterHookTargets{hook_target, hook_target};
    return commands::CommandOutcome{std::move(output), commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
