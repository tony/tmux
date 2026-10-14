/* Separator and comment semantics follow tmux cmd-parse.y at
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac (3.7), matching 3.4's
 * 9ae69c3795ab5ef6b4d760f6398cd9281151f632 for these rules. */
#include "commands/command_text.hpp"

#include "commands/command.hpp"

#include <utility>

namespace tmux_cxx::commands {
namespace {
/** @brief Track the quoting rule active for the current tmux argument. */
enum class QuoteMode { unquoted, single_quoted, double_quoted };

/** @brief Test whether one byte separates unquoted tmux arguments. */
bool is_argument_separator(unsigned char byte) { return byte == ' ' || byte == '\t'; }

/** @brief Reject bytes that cannot occur in this declared command-line subset. */
bool is_rejected_control_byte(unsigned char byte) { return byte < 0x20 || byte == 0x7f; }
} // namespace

Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view line) {
    if (line.empty() || line.size() > command_group_byte_limit) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command text line is empty or too long"});
    }

    std::vector<std::vector<std::string>> commands;
    std::vector<std::string> arguments;
    std::string argument;
    QuoteMode quote_mode = QuoteMode::unquoted;
    bool argument_started = false;
    bool escaped = false;
    std::size_t argument_count = 0;
    /** @brief Commit one started argument while enforcing the whole group's argument bound. */
    const auto finish_argument = [&] {
        if (!argument_started)
            return true;
        if (argument_count == command_group_argument_limit)
            return false;
        arguments.push_back(std::move(argument));
        argument.clear();
        argument_started = false;
        ++argument_count;
        return true;
    };
    /** @brief Commit one command while allowing repeated trailing separators. */
    const auto finish_command = [&] {
        if (!finish_argument())
            return false;
        if (!arguments.empty()) {
            commands.push_back(std::move(arguments));
            arguments.clear();
        }
        return true;
    };
    for (const unsigned char byte : line) {
        if (escaped) {
            if (is_rejected_control_byte(byte)) {
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command text contains a control byte"});
            }
            argument.push_back(static_cast<char>(byte));
            argument_started = true;
            escaped = false;
            continue;
        }
        if (quote_mode == QuoteMode::single_quoted) {
            if (byte == '\'') {
                quote_mode = QuoteMode::unquoted;
            } else if (is_rejected_control_byte(byte)) {
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command text contains a control byte"});
            } else {
                argument.push_back(static_cast<char>(byte));
            }
            continue;
        }
        if (quote_mode == QuoteMode::double_quoted) {
            if (byte == '"') {
                quote_mode = QuoteMode::unquoted;
            } else if (byte == '\\') {
                escaped = true;
            } else if (is_rejected_control_byte(byte)) {
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command text contains a control byte"});
            } else {
                argument.push_back(static_cast<char>(byte));
            }
            continue;
        }
        if (is_argument_separator(byte)) {
            if (!finish_argument())
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command group has too many arguments"});
            continue;
        }
        if (byte == '#' && !argument_started)
            break;
        if (byte == ';') {
            if (arguments.empty() && !argument_started && commands.empty())
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command text starts with a separator"});
            if (!finish_command())
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "command group has too many arguments"});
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
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "command text contains a control byte"});
        } else {
            argument.push_back(static_cast<char>(byte));
            argument_started = true;
        }
    }
    if (escaped || quote_mode != QuoteMode::unquoted) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command text has an incomplete quote"});
    }
    if (!finish_command()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "command group has too many arguments"});
    }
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
