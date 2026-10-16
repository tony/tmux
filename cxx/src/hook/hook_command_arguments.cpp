#include "hook/hook_command_arguments.hpp"

#include "hook/hook_description.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>

namespace tmux_cxx {
namespace {
/** @brief Name the closed set of hook command flags independently of their spelling. */
enum class HookFlag { global, window, pane, target, append, unset, fire };
/** @brief Declare one flag's spelling and whether inspection accepts it. */
struct HookFlagDescription {
    char spelling;        ///< Stock short flag.
    HookFlag flag;        ///< Typed syntax behavior.
    bool assignment_only; ///< Exclude mutation and firing flags from show-hooks.
};
constexpr std::array hook_flags{
    HookFlagDescription{'g', HookFlag::global, false},
    HookFlagDescription{'w', HookFlag::window, false},
    HookFlagDescription{'p', HookFlag::pane, false},
    HookFlagDescription{'t', HookFlag::target, false},
    HookFlagDescription{'a', HookFlag::append, true},
    HookFlagDescription{'u', HookFlag::unset, true},
    HookFlagDescription{'R', HookFlag::fire, true}}; ///< Immutable hook flag catalog.
} // namespace

Result<HookCommandArguments> read_hook_command_arguments(std::span<const std::string> arguments,
                                                         HookCommandKind kind) {
    HookCommandArguments parsed;
    while (parsed.next < arguments.size() && arguments[parsed.next].starts_with('-')) {
        const auto &group = arguments[parsed.next++];
        if (group == "--")
            break;
        if (group.size() == 1)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "empty hook flag group"});
        for (std::size_t index = 1; index < group.size(); ++index) {
            const auto flag =
                std::ranges::find(hook_flags, group[index], &HookFlagDescription::spelling);
            if (flag == hook_flags.end() ||
                (kind == HookCommandKind::inspection && flag->assignment_only))
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "unsupported hook flag"});
            switch (flag->flag) {
            case HookFlag::global:
                parsed.target.global = true;
                break;
            case HookFlag::window:
                parsed.target.window = true;
                break;
            case HookFlag::pane:
                parsed.target.pane = true;
                break;
            case HookFlag::append:
                parsed.append = true;
                break;
            case HookFlag::unset:
                parsed.unset = true;
                break;
            case HookFlag::fire:
                return std::unexpected(
                    TmuxError{TmuxErrorCode::unsupported, "explicit hook firing is unsupported"});
            case HookFlag::target:
                if (index + 1 < group.size()) {
                    parsed.target.text = group.substr(index + 1);
                } else if (parsed.next < arguments.size()) {
                    parsed.target.text = arguments[parsed.next++];
                } else {
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::invalid_argument, "hook -t requires a target"});
                }
                index = group.size();
                break;
            }
        }
    }
    return parsed;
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
