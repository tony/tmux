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

/** @brief Retain literal arguments, quoting, and physical source lines during one bounded parse. */
class CommandTextParser {
  public:
    /** @brief Borrow input and an optional diagnostic filename for this parse only. */
    CommandTextParser(std::string_view input, std::optional<std::string_view> source_file)
        : text_(input), filename_(source_file), configuration_(source_file.has_value()) {}
    /** @brief Return owned commands or the first error with its physical source location. */
    Result<std::vector<ParsedTextCommand>> parse();

  private:
    /** @brief Consume one source byte, advancing past a paired line ending or continuation byte. */
    Result<void> read_byte(std::size_t &index);
    /** @brief Attach the current physical source line to configuration preparation failures. */
    std::unexpected<TmuxError> failure(TmuxErrorCode code, std::string message) const;
    /** @brief Commit one started argument while enforcing the whole group's argument bound. */
    Result<void> finish_argument();
    /** @brief Commit one command while allowing repeated trailing separators. */
    Result<void> finish_command();

    std::string_view text_; ///< Borrowed text consumed before the parser is destroyed.
    std::optional<std::string_view> filename_; ///< Borrowed configuration diagnostic name.
    bool configuration_; ///< Select file grammar and limits instead of control-line rules.
    std::uint32_t physical_line_ = 1;         ///< Diagnostic line including consumed continuations.
    std::vector<ParsedTextCommand> commands_; ///< Complete commands awaiting successful parsing.
    std::vector<std::string> arguments_;      ///< Complete arguments of the unfinished command.
    std::string argument_;                    ///< Decoded bytes of the unfinished argument.
    QuoteMode quote_mode_ = QuoteMode::unquoted;  ///< Active delimiter rule.
    std::optional<QuoteMode> last_content_quote_; ///< Quoting context of the last appended byte.
    bool argument_started_ = false;               ///< Preserve empty quoted arguments.
    bool escaped_ = false;                        ///< Interpret the next byte as an escape operand.
    bool comment_ = false; ///< Skip comments until an uncontinued newline or end of input.
    bool quoted_indentation_ = false; ///< Discard indentation after a quoted newline.
    bool line_has_command_ = false;   ///< Permit repeated separators after a command on this line.
    std::size_t backslash_run_ = 0;   ///< Consecutive backslashes before continuation detection.
    std::size_t argument_count_ = 0;  ///< Complete arguments counted across the entire input.
    std::size_t argument_bytes_ = 0;  ///< Complete argument bytes including terminators.
};

std::unexpected<TmuxError> CommandTextParser::failure(TmuxErrorCode code,
                                                      std::string message) const {
    if (filename_)
        message = std::string(*filename_) + ":" + std::to_string(physical_line_) + ": " + message;
    return std::unexpected(TmuxError{code, std::move(message)});
}

Result<void> CommandTextParser::finish_argument() {
    if (!argument_started_)
        return {};
    if (!configuration_ && argument_count_ == command_group_argument_limit)
        return failure(TmuxErrorCode::invalid_argument, "command group has too many arguments");
    if (configuration_ && arguments_.empty() && is_environment_assignment(argument_))
        return failure(TmuxErrorCode::unsupported, "configuration assignments are unsupported");
    if (configuration_ && argument_.size() >= command_file_argument_byte_limit - argument_bytes_)
        return failure(TmuxErrorCode::invalid_argument, "configuration arguments exceed 256 KiB");
    argument_bytes_ += argument_.size() + 1;
    arguments_.push_back(std::move(argument_));
    argument_.clear();
    argument_started_ = false;
    last_content_quote_.reset();
    ++argument_count_;
    return {};
}

Result<void> CommandTextParser::finish_command() {
    if (auto finished = finish_argument(); !finished)
        return finished;
    if (!arguments_.empty()) {
        if (configuration_ && commands_.size() == command_file_command_limit)
            return failure(TmuxErrorCode::invalid_argument, "configuration exceeds 256 commands");
        commands_.push_back({std::move(arguments_), physical_line_});
        arguments_.clear();
        line_has_command_ = true;
    }
    return {};
}

Result<void> CommandTextParser::read_byte(std::size_t &index) {
    auto byte = static_cast<unsigned char>(text_[index]);
    const auto preceding_backslashes = backslash_run_;
    backslash_run_ = byte == '\\' ? backslash_run_ + 1 : 0;
    if (configuration_ && byte == '\\' && preceding_backslashes % 2 == 0 &&
        index + 1 != text_.size() && text_[index + 1] == '\n') {
        ++index;
        ++physical_line_;
        backslash_run_ = 0;
        return {};
    }
    if (configuration_ && quote_mode_ == QuoteMode::unquoted && byte == '\r' &&
        index + 1 != text_.size() && text_[index + 1] == '\n') {
        ++index;
        byte = '\n';
    }
    if (configuration_ && byte == '\n') {
        comment_ = false;
        if (quote_mode_ == QuoteMode::unquoted) {
            if (escaped_)
                return failure(TmuxErrorCode::unsupported,
                               "configuration continuations require a line feed");
            if (auto finished = finish_command(); !finished)
                return std::unexpected(finished.error());
            line_has_command_ = false;
        } else {
            argument_.push_back('\n');
            quoted_indentation_ = true;
        }
        ++physical_line_;
        return {};
    }
    if (comment_)
        return {};
    if (quoted_indentation_) {
        if (is_argument_separator(byte))
            return {};
        quoted_indentation_ = false;
        if (byte == '#') {
            const auto following = after_line_continuations(text_.substr(index + 1));
            if (following.empty() ||
                std::string_view(",#{}:").find(following.front()) == std::string_view::npos) {
                comment_ = true;
                return {};
            }
        }
    }
    if (escaped_) {
        if (is_rejected_control_byte(byte)) {
            return failure(TmuxErrorCode::invalid_argument, "command text contains a control byte");
        }
        if (configuration_ &&
            std::string_view("01234567abefsvrntuU").find(static_cast<char>(byte)) !=
                std::string_view::npos)
            return failure(TmuxErrorCode::unsupported,
                           "configuration escape decoding is unsupported");
        argument_.push_back(static_cast<char>(byte));
        argument_started_ = true;
        escaped_ = false;
        last_content_quote_ = quote_mode_;
        return {};
    }
    if (quote_mode_ == QuoteMode::single_quoted) {
        if (byte == '\'') {
            quote_mode_ = QuoteMode::unquoted;
        } else if (is_rejected_control_byte(byte) && !(configuration_ && byte == '\t')) {
            return failure(TmuxErrorCode::invalid_argument, "command text contains a control byte");
        } else {
            argument_.push_back(static_cast<char>(byte));
            last_content_quote_ = quote_mode_;
        }
        return {};
    }
    if (configuration_ && ((byte == '$' && starts_environment_expansion(text_.substr(index + 1))) ||
                           (byte == '~' && last_content_quote_ != quote_mode_)))
        return failure(TmuxErrorCode::unsupported,
                       "configuration environment and home expansion are unsupported");
    if (quote_mode_ == QuoteMode::double_quoted) {
        if (byte == '"') {
            quote_mode_ = QuoteMode::unquoted;
        } else if (byte == '\\') {
            escaped_ = true;
        } else if (is_rejected_control_byte(byte) && !(configuration_ && byte == '\t')) {
            return failure(TmuxErrorCode::invalid_argument, "command text contains a control byte");
        } else {
            argument_.push_back(static_cast<char>(byte));
            last_content_quote_ = quote_mode_;
        }
        return {};
    }
    if (is_argument_separator(byte)) {
        if (auto finished = finish_argument(); !finished)
            return std::unexpected(finished.error());
        return {};
    }
    if (byte == '#' && !argument_started_) {
        comment_ = true;
        return {};
    }
    if (configuration_ && (byte == '{' || byte == '}'))
        return failure(TmuxErrorCode::unsupported,
                       "configuration command-list arguments are unsupported");
    if (configuration_ && byte == '%' && !argument_started_ &&
        is_directive_token(text_.substr(index)))
        return failure(TmuxErrorCode::unsupported, "configuration directives are unsupported");
    if (byte == ';') {
        if (arguments_.empty() && !argument_started_ &&
            (configuration_ ? !line_has_command_ : commands_.empty()))
            return failure(TmuxErrorCode::invalid_argument, "command text starts with a separator");
        if (auto finished = finish_command(); !finished)
            return std::unexpected(finished.error());
        return {};
    }
    if (byte == '\'') {
        quote_mode_ = QuoteMode::single_quoted;
        argument_started_ = true;
    } else if (byte == '"') {
        quote_mode_ = QuoteMode::double_quoted;
        argument_started_ = true;
    } else if (byte == '\\') {
        escaped_ = true;
        argument_started_ = true;
    } else if (is_rejected_control_byte(byte)) {
        return failure(TmuxErrorCode::invalid_argument, "command text contains a control byte");
    } else {
        argument_.push_back(static_cast<char>(byte));
        argument_started_ = true;
        last_content_quote_ = quote_mode_;
    }
    return {};
}

Result<std::vector<ParsedTextCommand>> CommandTextParser::parse() {
    if ((!configuration_ && text_.empty()) ||
        text_.size() > (configuration_ ? command_file_byte_limit : command_group_byte_limit))
        return failure(TmuxErrorCode::invalid_argument,
                       configuration_ ? "configuration text exceeds 1 MiB"
                                      : "command text line is empty or too long");

    for (std::size_t index = 0; index != text_.size(); ++index) {
        if (auto consumed = read_byte(index); !consumed)
            return std::unexpected(consumed.error());
        if (comment_ && !configuration_)
            break;
    }
    if (escaped_ || quote_mode_ != QuoteMode::unquoted) {
        return failure(TmuxErrorCode::invalid_argument, "command text has an incomplete quote");
    }
    if (auto finished = finish_command(); !finished)
        return std::unexpected(finished.error());
    return std::move(commands_);
}
} // namespace

Result<std::vector<ParsedTextCommand>> parse_configuration_commands(std::string_view text,
                                                                    std::string_view filename) {
    return CommandTextParser(text, filename).parse();
}

Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view line) {
    auto parsed = CommandTextParser(line, std::nullopt).parse();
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
