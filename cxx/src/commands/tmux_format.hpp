#pragma once

#include "commands/format_field_catalog.hpp"
#include "commands/tmux_format_context.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
inline constexpr std::size_t maximum_command_output_bytes = 1024 * 1024;
///< Shared command and expansion byte bound.
/** @brief Grammar subset owned by compiled tmux formats. */
inline constexpr std::string_view format_expression_support =
    "formats support escapes, modern condition/value pairs with optional fallback, ==/!=/&&/||; "
    "jobs, other modifiers, and option/environment lookup are unsupported";
/** @brief Resource bounds applied during format compilation. */
inline constexpr std::string_view format_expression_bounds_support =
    "formats are bounded to 64 KiB and 32 nested fields";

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
    /** @brief Return available fields in spelling order; names are owned and text values may borrow
     * the context. */
    static std::vector<std::pair<std::string, FormatValue>>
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
