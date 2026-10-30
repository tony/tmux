#include "hook/hook_command_arguments.hpp"

#include "hook/hook_description.hpp"

#include <charconv>
#include <limits>

namespace tmux_cxx {
HookCommandTarget read_hook_command_target(const commands::CommandArguments &arguments) {
    HookCommandTarget target;
    target.global = arguments.flag('g');
    target.window = arguments.flag('w');
    target.pane = arguments.flag('p');
    if (const auto text = arguments.value('t'))
        target.text = *text;
    return target;
}

Result<HookCommandName> read_hook_command_name(std::string_view text) {
    const auto bracket = text.find('[');
    HookCommandName selected{std::string(text.substr(0, bracket)), std::nullopt};
    if (!valid_hook_name(selected.name))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "invalid hook name"});
    if (bracket == text.npos)
        return selected;
    if (!text.ends_with(']'))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unterminated hook index"});
    const auto digits = text.substr(bracket + 1, text.size() - bracket - 2);
    std::uint32_t index = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), index);
    if (error != std::errc{} || end != digits.data() + digits.size() ||
        index > static_cast<std::uint32_t>(std::numeric_limits<int>::max()))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "hook index requires 0..2147483647"});
    selected.index = index;
    return selected;
}
} // namespace tmux_cxx
