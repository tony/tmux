#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <memory>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Compile bounded tmux format grammar before observing or emitting command rows. */
class TmuxFormat {
  public:
    /** @brief Transfer ownership of one compiled format expression. */
    TmuxFormat(TmuxFormat &&) noexcept;
    /** @brief Replace the owned expression with another compiled format. */
    TmuxFormat &operator=(TmuxFormat &&) noexcept;
    /** @brief Release the compiled expression tree. */
    ~TmuxFormat();
    /** @brief Retain a validated expression; reject jobs, unsupported operators, and malformed
     * nesting. */
    static Result<TmuxFormat> compile(std::string_view expression);
    /** @brief Expand one captured row without reparsing substituted text; unknown fields produce
     * empty text. */
    Result<std::string> expand(const TmuxFormatContext &context) const;
    /** @brief Apply tmux truth semantics: only empty text and the literal "0" are false. */
    static bool truth(std::string_view value);
    /** @brief Return available entity fields in stable spelling order. */
    static std::vector<std::pair<std::string_view, FormatValue>>
    fields(const TmuxFormatContext &context);

  private:
    friend class TmuxFormatParser;
    struct Expression;
    /** @brief Retain one validated expression tree without mutable shared state. */
    explicit TmuxFormat(std::unique_ptr<const Expression> expression);
    std::unique_ptr<const Expression> expression_; ///< Exclusively owned validated grammar.
};
/** @brief Append command text within the shared one-mebibyte stock output bound. */
Result<void> append_command_output(std::string &output, std::string_view text);
/** @brief Render literal text and exact typed values using tmux identity prefixes. */
std::string format_value_text(const FormatValue &value);
} // namespace tmux_cxx::commands
