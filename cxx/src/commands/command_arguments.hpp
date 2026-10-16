#pragma once

#include "commands/command_limits.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Declare whether a short command flag consumes a following or attached value. */
enum class CommandFlagArgument { none, required };
/** @brief Declare a supported flag beside the command that interprets it. */
struct CommandFlag {
    char name;                    ///< Case-sensitive ASCII letter or digit.
    CommandFlagArgument argument; ///< Required value or repeatable presence flag.
};
/** @brief Borrow validated flag declarations and positional arity for one command. */
struct CommandArgumentSyntax {
    /** @brief Reject ambiguous flag declarations and impossible positional bounds at compile time.
     */
    consteval CommandArgumentSyntax(std::span<const CommandFlag> declarations, std::size_t minimum,
                                    std::size_t maximum)
        : flags(declarations), minimum_positionals(minimum), maximum_positionals(maximum) {
        if (minimum > maximum || maximum > command_group_argument_limit)
            throw "invalid positional argument bounds";
        for (std::size_t index = 0; index < flags.size(); ++index) {
            const auto flag = flags[index];
            if (!((flag.name >= 'a' && flag.name <= 'z') ||
                  (flag.name >= 'A' && flag.name <= 'Z') ||
                  (flag.name >= '0' && flag.name <= '9')) ||
                (flag.argument != CommandFlagArgument::none &&
                 flag.argument != CommandFlagArgument::required))
                throw "invalid command flag";
            for (const auto earlier : flags.first(index))
                if (earlier.name == flag.name)
                    throw "duplicate command flag";
        }
    }
    std::span<const CommandFlag> flags; ///< Static declarations owned by the command.
    std::size_t minimum_positionals;    ///< Minimum arguments after flag parsing.
    std::size_t maximum_positionals;    ///< Maximum arguments after flag parsing.
};
/** @brief Own one flag's occurrences and ordered values independently of parser storage. */
struct CommandFlagValues {
    char name;                       ///< Declared short spelling.
    std::size_t count = 0;           ///< Occurrences, including repeated valueless flags.
    std::vector<std::string> values; ///< Values in input order; empty for presence flags.
};
/** @brief Retain parsed flags and positional arguments for typed execution and hook formats. */
class CommandArguments {
  public:
    /** @brief Parse declared grouped flags and attached values; stop at -- or the first positional.
     * @details Repeated values retain input order; lookup uses the last. Unknown flags and input
     * exceeding command bounds fail before effects. */
    static Result<CommandArguments> parse(CommandArgumentSyntax syntax,
                                          std::span<const std::string> arguments);
    /** @brief Borrow positional values until this object is moved, assigned, or destroyed. */
    std::span<const std::string> positional() const noexcept { return positional_; }
    /** @brief Borrow present flags in ASCII spelling order with their original value order. */
    std::span<const CommandFlagValues> flags() const noexcept { return flags_; }
    /** @brief Return a present flag and its occurrences, or null when absent. */
    const CommandFlagValues *flag(char name) const noexcept;
    /** @brief Borrow the last value; absent and valueless flags return no value. */
    std::optional<std::string_view> value(char name) const noexcept;
    /** @brief Render normalized flags followed by positional arguments using modern tmux escaping.
     */
    std::string display() const;
    /** @brief Count owned value bytes and terminators for bounded retention. */
    std::size_t text_bytes() const noexcept;

  private:
    std::vector<CommandFlagValues> flags_; ///< Sorted present flags with owned repeated values.
    std::vector<std::string> positional_;  ///< Owned values after flags and their arguments.
};
} // namespace tmux_cxx::commands
