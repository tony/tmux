/* Separator and comment semantics follow tmux cmd-parse.y at
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac (3.7), matching 3.4's
 * 9ae69c3795ab5ef6b4d760f6398cd9281151f632 for these rules. */
#include "commands/command_text.hpp"

#include "commands/command.hpp"

#include <optional>
#include <utility>

namespace tmux_cxx::commands {
namespace {
/** @brief Track the quoting rule active for the current tmux argument. */
enum class QuoteMode { unquoted, single_quoted, double_quoted };

/** @brief Test whether one byte separates unquoted tmux arguments. */
bool is_argument_separator(unsigned char byte) { return byte == ' ' || byte == '\t'; }

/** @brief Reject bytes that cannot occur in this declared command-line subset. */
bool is_rejected_control_byte(unsigned char byte) { return byte < 0x20 || byte == 0x7f; }

/** @brief Recognize assignment tokens whose parse-time environment effects are not implemented. */
bool is_environment_assignment(std::string_view text) {
    const auto equal = text.find('=');
    if (equal == text.npos || equal == 0)
        return false;
    for (std::size_t index = 0; index != equal; ++index) {
        const auto byte = text[index];
        if (byte != '_' && !(byte >= 'a' && byte <= 'z') && !(byte >= 'A' && byte <= 'Z') &&
            !(index != 0 && byte >= '0' && byte <= '9'))
            return false;
    }
    return true;
}

/** @brief Skip continued physical line breaks when inspecting the next tmux token byte. */
std::string_view after_line_continuations(std::string_view text) noexcept {
    while (text.starts_with("\\\n"))
        text.remove_prefix(2);
    return text;
}

/** @brief Distinguish tmux directive tokens from numeric pane targets and literal percent tokens.
 */
bool is_directive_token(std::string_view text) {
    while (!(text = after_line_continuations(text)).empty()) {
        const auto byte = text.front();
        if (std::string_view(" \t\r\n").find(byte) != std::string_view::npos)
            break;
        if (byte != '%' && !(byte >= '0' && byte <= '9'))
            return true;
        text.remove_prefix(1);
    }
    return false;
}

/** @brief Recognize environment expansion while preserving literal numeric session targets. */
bool starts_environment_expansion(std::string_view following) {
    following = after_line_continuations(following);
    if (following.empty())
        return false;
    const auto byte = following.front();
    return byte == '{' || byte == '_' || (byte >= 'a' && byte <= 'z') ||
           (byte >= 'A' && byte <= 'Z');
}

/** @brief Share literal tokenization while keeping configuration locations and limits explicit. */
Result<std::vector<ParsedTextCommand>> parse_text(std::string_view text,
                                                  std::optional<std::string_view> filename) {
    const bool configuration = filename.has_value();
    std::uint32_t physical_line = 1;
    /** @brief Attach the current physical source line to configuration preparation failures. */
    const auto failure = [&](TmuxErrorCode code, std::string message) {
        if (filename)
            message = std::string(*filename) + ":" + std::to_string(physical_line) + ": " + message;
        return std::unexpected(TmuxError{code, std::move(message)});
    };
    if ((!configuration && text.empty()) ||
        text.size() > (configuration ? command_file_byte_limit : command_group_byte_limit))
        return failure(TmuxErrorCode::invalid_argument,
                       configuration ? "configuration text exceeds 1 MiB"
                                     : "command text line is empty or too long");

    std::vector<ParsedTextCommand> commands;
    std::vector<std::string> arguments;
    std::string argument;
    QuoteMode quote_mode = QuoteMode::unquoted;
    std::optional<QuoteMode> last_content_quote;
    bool argument_started = false;
    bool escaped = false;
    bool comment = false;
    bool quoted_indentation = false;
    bool line_has_command = false;
    std::size_t backslash_run = 0;
    std::size_t argument_count = 0;
    std::size_t argument_bytes = 0;
    /** @brief Commit one started argument while enforcing the whole group's argument bound. */
    const auto finish_argument = [&]() -> Result<void> {
        if (!argument_started)
            return {};
        if (!configuration && argument_count == command_group_argument_limit)
            return failure(TmuxErrorCode::invalid_argument, "command group has too many arguments");
        if (configuration && arguments.empty() && is_environment_assignment(argument))
            return failure(TmuxErrorCode::unsupported, "configuration assignments are unsupported");
        if (configuration && argument.size() >= command_file_argument_byte_limit - argument_bytes)
            return failure(TmuxErrorCode::invalid_argument,
                           "configuration arguments exceed 256 KiB");
        argument_bytes += argument.size() + 1;
        arguments.push_back(std::move(argument));
        argument.clear();
        argument_started = false;
        last_content_quote.reset();
        ++argument_count;
        return {};
    };
    /** @brief Commit one command while allowing repeated trailing separators. */
    const auto finish_command = [&]() -> Result<void> {
        if (auto finished = finish_argument(); !finished)
            return finished;
        if (!arguments.empty()) {
            if (configuration && commands.size() == command_file_command_limit)
                return failure(TmuxErrorCode::invalid_argument,
                               "configuration exceeds 256 commands");
            commands.push_back({std::move(arguments), physical_line});
            arguments.clear();
            line_has_command = true;
        }
        return {};
    };
    for (std::size_t index = 0; index != text.size(); ++index) {
        auto byte = static_cast<unsigned char>(text[index]);
        const auto preceding_backslashes = backslash_run;
        backslash_run = byte == '\\' ? backslash_run + 1 : 0;
        if (configuration && byte == '\\' && preceding_backslashes % 2 == 0 &&
            index + 1 != text.size() && text[index + 1] == '\n') {
            ++index;
            ++physical_line;
            backslash_run = 0;
            continue;
        }
        if (configuration && quote_mode == QuoteMode::unquoted && byte == '\r' &&
            index + 1 != text.size() && text[index + 1] == '\n') {
            ++index;
            byte = '\n';
        }
        if (configuration && byte == '\n') {
            comment = false;
            if (quote_mode == QuoteMode::unquoted) {
                if (escaped)
                    return failure(TmuxErrorCode::unsupported,
                                   "configuration continuations require a line feed");
                if (auto finished = finish_command(); !finished)
                    return std::unexpected(finished.error());
                line_has_command = false;
            } else {
                argument.push_back('\n');
                quoted_indentation = true;
            }
            ++physical_line;
            continue;
        }
        if (comment)
            continue;
        if (quoted_indentation) {
            if (is_argument_separator(byte))
                continue;
            quoted_indentation = false;
            if (byte == '#') {
                const auto following = after_line_continuations(text.substr(index + 1));
                if (following.empty() ||
                    std::string_view(",#{}:").find(following.front()) == std::string_view::npos) {
                    comment = true;
                    continue;
                }
            }
        }
        if (escaped) {
            if (is_rejected_control_byte(byte)) {
                return failure(TmuxErrorCode::invalid_argument,
                               "command text contains a control byte");
            }
            if (configuration &&
                std::string_view("01234567abefsvrntuU").find(static_cast<char>(byte)) !=
                    std::string_view::npos)
                return failure(TmuxErrorCode::unsupported,
                               "configuration escape decoding is unsupported");
            argument.push_back(static_cast<char>(byte));
            argument_started = true;
            escaped = false;
            last_content_quote = quote_mode;
            continue;
        }
        if (quote_mode == QuoteMode::single_quoted) {
            if (byte == '\'') {
                quote_mode = QuoteMode::unquoted;
            } else if (is_rejected_control_byte(byte) && !(configuration && byte == '\t')) {
                return failure(TmuxErrorCode::invalid_argument,
                               "command text contains a control byte");
            } else {
                argument.push_back(static_cast<char>(byte));
                last_content_quote = quote_mode;
            }
            continue;
        }
        if (configuration &&
            ((byte == '$' && starts_environment_expansion(text.substr(index + 1))) ||
             (byte == '~' && last_content_quote != quote_mode)))
            return failure(TmuxErrorCode::unsupported,
                           "configuration environment and home expansion are unsupported");
        if (quote_mode == QuoteMode::double_quoted) {
            if (byte == '"') {
                quote_mode = QuoteMode::unquoted;
            } else if (byte == '\\') {
                escaped = true;
            } else if (is_rejected_control_byte(byte) && !(configuration && byte == '\t')) {
                return failure(TmuxErrorCode::invalid_argument,
                               "command text contains a control byte");
            } else {
                argument.push_back(static_cast<char>(byte));
                last_content_quote = quote_mode;
            }
            continue;
        }
        if (is_argument_separator(byte)) {
            if (auto finished = finish_argument(); !finished)
                return std::unexpected(finished.error());
            continue;
        }
        if (byte == '#' && !argument_started) {
            if (!configuration)
                break;
            comment = true;
            continue;
        }
        if (configuration && (byte == '{' || byte == '}'))
            return failure(TmuxErrorCode::unsupported,
                           "configuration command-list arguments are unsupported");
        if (configuration && byte == '%' && !argument_started &&
            is_directive_token(text.substr(index)))
            return failure(TmuxErrorCode::unsupported, "configuration directives are unsupported");
        if (byte == ';') {
            if (arguments.empty() && !argument_started &&
                (configuration ? !line_has_command : commands.empty()))
                return failure(TmuxErrorCode::invalid_argument,
                               "command text starts with a separator");
            if (auto finished = finish_command(); !finished)
                return std::unexpected(finished.error());
            continue;
        }
        if (byte == '\'') {
            quote_mode = QuoteMode::single_quoted;
            argument_started = true;
        } else if (byte == '"') {
            quote_mode = QuoteMode::double_quoted;
            argument_started = true;
        } else if (byte == '\\') {
            escaped = true;
            argument_started = true;
        } else if (is_rejected_control_byte(byte)) {
            return failure(TmuxErrorCode::invalid_argument, "command text contains a control byte");
        } else {
            argument.push_back(static_cast<char>(byte));
            argument_started = true;
            last_content_quote = quote_mode;
        }
    }
    if (escaped || quote_mode != QuoteMode::unquoted) {
        return failure(TmuxErrorCode::invalid_argument, "command text has an incomplete quote");
    }
    if (auto finished = finish_command(); !finished)
        return std::unexpected(finished.error());
    return commands;
}
} // namespace

Result<std::vector<ParsedTextCommand>> parse_configuration_commands(std::string_view text,
                                                                    std::string_view filename) {
    return parse_text(text, filename);
}

Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view line) {
    auto parsed = parse_text(line, std::nullopt);
    if (!parsed)
        return std::unexpected(parsed.error());
    std::vector<std::vector<std::string>> commands;
    commands.reserve(parsed->size());
    for (auto &command : *parsed)
        commands.push_back(std::move(command.arguments));
    return commands;
}

Result<std::vector<std::string>> parse_command_line(std::string_view line) {
    auto commands = parse_command_list(line);
    if (!commands)
        return std::unexpected(commands.error());
    if (commands->size() != 1)
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "exactly one command required"});
    return std::move(commands->front());
}
} // namespace tmux_cxx::commands
