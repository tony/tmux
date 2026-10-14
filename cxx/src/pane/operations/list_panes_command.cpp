#include "pane/operations/list_panes_command.hpp"

#include "commands/tmux_format.hpp"

namespace tmux_cxx {
namespace {
constexpr std::string_view pane_template =
    "#{pane_index}: [#{pane_width}x#{pane_height}"
    "#{?pane_floating_flag, #{pane_x}#,#{pane_y}#,#{pane_z}}] "
    "[history #{history_size}/#{history_limit}, #{history_bytes} bytes] #{pane_id}"
    "#{?pane_active, (active),}#{?pane_dead, (dead),}";
///< Upstream pane detail suffix; unsupported floating panes always leave its branch empty.

/** @brief Render one complete logical pane list without changing membership or active selection. */
Result<void> append_window_panes(const commands::FormatTargets &targets,
                                 commands::FormatWindowTarget window,
                                 const commands::TmuxFormat &format,
                                 const std::optional<commands::TmuxFormat> &filter,
                                 std::string &output) {
    for (std::size_t index = 0; index < window.panes.size(); ++index) {
        if (window.context.pane->pane.id != window.panes[index].id) {
            if (auto selected =
                    commands::select_format_pane(targets, window, window.panes[index].id);
                !selected) {
                return selected;
            }
        }
        window.context.line = index;
        if (filter) {
            auto predicate = filter->expand(window.context);
            if (!predicate)
                return std::unexpected(predicate.error());
            if (!commands::TmuxFormat::truth(*predicate))
                continue;
        }
        auto line = format.expand(window.context);
        if (!line)
            return std::unexpected(line.error());
        if (auto appended = commands::append_command_output(output, *line + "\n"); !appended) {
            return appended;
        }
    }
    return {};
}
} // namespace

Result<ListPanesCommand::Request> ListPanesCommand::read(std::span<const std::string> arguments) {
    using Flag = commands::FormatCommandFlag;
    return commands::read_format_command_options(arguments,
                                                 commands::format_flag_mask(Flag::all) |
                                                     commands::format_flag_mask(Flag::session) |
                                                     commands::format_flag_mask(Flag::target) |
                                                     commands::format_flag_mask(Flag::expression) |
                                                     commands::format_flag_mask(Flag::filter));
}

Result<commands::CommandOutcome> ListPanesCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    using Flag = commands::FormatCommandFlag;
    const bool all = request.has(Flag::all);
    const bool session_scope = request.has(Flag::session);
    const std::string default_expression = (all             ? "#{session_name}:#{window_index}."
                                            : session_scope ? "#{window_index}."
                                                            : "") +
                                           std::string(pane_template);
    auto format =
        commands::TmuxFormat::compile(request.expression ? std::string_view(*request.expression)
                                                         : std::string_view(default_expression));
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
    std::optional<commands::FormatWindowTarget> selected;
    if (!all || request.target) {
        auto target = commands::resolve_format_target(
            *targets,
            request.target ? std::optional<std::string_view>{*request.target} : std::nullopt);
        if (!target)
            return std::unexpected(target.error());
        selected.emplace(std::move(*target));
    }
    std::string output;
    if (!all && !session_scope) {
        if (auto appended =
                append_window_panes(*targets, std::move(*selected), *format, filter, output);
            !appended) {
            return std::unexpected(appended.error());
        }
    } else {
        for (const auto &session : targets->sessions) {
            if (!all && session.values.session.id != selected->context.session->session.id)
                continue;
            for (const auto &link : session.links) {
                auto window = commands::capture_format_window(*targets, session, link);
                if (!window)
                    return std::unexpected(window.error());
                if (auto appended =
                        append_window_panes(*targets, std::move(*window), *format, filter, output);
                    !appended) {
                    return std::unexpected(appended.error());
                }
            }
        }
    }
    return commands::CommandOutcome{std::move(output), commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
