#include "pane/command_output.hpp"

#include "commands/command.hpp"

#include <utility>

namespace tmux_cxx {
PaneCommandOutput::PaneCommandOutput(terminal::CellSize size) : terminal_(size) {}

Result<CommandOutputChange> PaneCommandOutput::append(std::string_view text) {
    if (text.size() > commands::command_group_byte_limit)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command view append exceeds 64 KiB"});
    if (text.empty())
        return CommandOutputChange{0, false};
    const auto before = terminal_.history_usage();
    const auto original = terminal_.snapshot();
    /** @brief Parse one fragment and discard generated replies even after contained failure. */
    const auto ingest = [this](std::string_view bytes) -> Result<void> {
        auto parsed = terminal_.ingest_program_output(bytes);
        (void)terminal_.take_program_replies();
        return parsed;
    };
    std::size_t begin = 0;
    while (begin < text.size()) {
        if (has_line_) {
            if (auto parsed = ingest("\r\n"); !parsed)
                return std::unexpected(parsed.error());
        }
        const auto separator = text.find('\n', begin);
        const auto end = separator == std::string_view::npos ? text.size() : separator;
        if (auto parsed = ingest(text.substr(begin, end - begin)); !parsed)
            return std::unexpected(parsed.error());
        has_line_ = true;
        if (separator == std::string_view::npos)
            break;
        begin = separator + 1;
    }
    const auto after = terminal_.history_usage();
    const auto current = terminal_.snapshot();
    return CommandOutputChange{after.discarded_lines - before.discarded_lines,
                               after.clear_count != before.clear_count ||
                                   current.alternate_screen != original.alternate_screen};
}

CopyModeBacking PaneCommandOutput::capture() const {
    auto captured = terminal_.history_snapshot();
    return {captured.size,
            {0, 0},
            0,
            std::move(captured.lines),
            CommandOutputSource{captured.revision, captured.complete,
                                terminal_.history_usage().discarded_lines != 0}};
}

} // namespace tmux_cxx
