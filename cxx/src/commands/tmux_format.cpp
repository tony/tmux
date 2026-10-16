#include "commands/tmux_format.hpp"
#include "hook/format_fields.hpp"

#include "pane/format_fields.hpp"
#include "session/format_fields.hpp"
#include "window/format_fields.hpp"
#include "window_link/format_fields.hpp"

#include <algorithm>
#include <array>

namespace tmux_cxx::commands {
namespace {
/** @brief Resolve the most specific captured entity field before falling back to its enclosing
 * scope. */
std::optional<FormatValue> read_field(std::string_view name, const TmuxFormatContext &context) {
    if (context.hook)
        if (auto value = read_hook_format_field(name, *context.hook))
            return value;
    if (context.pane)
        if (auto value = pane_format_fields().read(name, *context.pane))
            return value;
    if (context.window)
        if (auto value = window_format_fields().read(name, *context.window))
            return value;
    if (context.window_link)
        if (auto value = window_link_format_fields().read(name, *context.window_link))
            return value;
    if (context.session)
        if (auto value = session_format_fields().read(name, *context.session))
            return value;
    if (name == "line" && context.line)
        return FormatValue{*context.line};
    return std::nullopt;
}
/** @brief Classify malformed or unsupported format grammar without invoking server behavior. */
TmuxError format_error(std::string_view reason) {
    return {TmuxErrorCode::invalid_argument, std::string(reason)};
}
} // namespace

/** @brief Own closed expression alternatives, each retaining only its required children. */
struct TmuxFormat::Expression {
    /** @brief Preserve literal source text independently of entity values. */
    struct Literal {
        std::string text; ///< Decoded grammar bytes emitted without field lookup.
    };
    /** @brief Retain one tmux field spelling for captured-context lookup. */
    struct Field {
        std::string name; ///< Owned immutable spelling resolved against captured entity values.
    };
    /** @brief Retain an ordered sequence of literal and expanded parts. */
    struct Sequence {
        std::vector<std::unique_ptr<const Expression>> parts; ///< Ordered exclusively owned parts.
    };
    /** @brief Select the first true condition and preserve an optional fallback. */
    struct Conditional {
        /** @brief Retain a conditional's source to recognize unchanged unresolved expansions. */
        struct Branch {
            std::unique_ptr<const Expression> condition; ///< Owned predicate expression.
            std::unique_ptr<const Expression> value; ///< Selected output, evaluated only if true.
            std::optional<std::string>
                unresolved_source; ///< Original hash expression; unchanged expansion is false.
        };
        std::vector<Branch> branches; ///< Ordered condition/value pairs, first match wins.
        std::unique_ptr<const Expression> fallback; ///< Optional final output if no branch matches.
    };
    /** @brief Declare supported two-operand comparisons and logical expressions. */
    enum class BinaryOperator { equal, not_equal, logical_and, logical_or };
    /** @brief Own both operands of one declared comparison or logical expression. */
    struct Binary {
        BinaryOperator operation;                ///< Closed pure comparison or truth operation.
        std::unique_ptr<const Expression> left;  ///< Owned first operand.
        std::unique_ptr<const Expression> right; ///< Owned second operand.
    };
    /** @brief Adopt one expression alternative without sharing mutable grammar. */
    template <class Node> explicit Expression(Node value) : node(std::move(value)) {}
    std::variant<Literal, Field, Sequence, Conditional, Binary>
        node; ///< Exclusive grammar alternatives.
};

/** @brief Compile and evaluate bounded tmux grammar independently of entity enumeration. */
class TmuxFormatParser {
    using Expression = TmuxFormat::Expression; ///< Parsed grammar owned by the public format value.
    using Parsed = Result<std::unique_ptr<const Expression>>; ///< Recoverable grammar result.
  public:
    /** @brief Compile field expressions, escapes, aliases, and nested conditional operands. */
    static Parsed parse(std::string_view text, std::size_t depth = 0) {
        if (depth > 32)
            return std::unexpected(format_error("format nesting exceeds 32 levels"));
        Expression::Sequence sequence;
        std::string literal;
        /** @brief Transfer accumulated literal text without interpreting substituted values. */
        const auto flush = [&] {
            if (!literal.empty()) {
                sequence.parts.push_back(
                    std::make_unique<const Expression>(Expression::Literal{std::move(literal)}));
                literal.clear();
            }
        };
        for (std::size_t index = 0; index < text.size();) {
            if (text[index] != '#' || index + 1 == text.size()) {
                literal += text[index++];
                continue;
            }
            const auto next = text[index + 1];
            if (next == '#' || next == ',' || next == '}') {
                literal += next;
                index += 2;
                continue;
            }
            if (next == '(')
                return std::unexpected(format_error("format jobs are unsupported"));
            if (next == '{') {
                flush();
                const auto end = closing_brace(text, index + 2);
                if (!end)
                    return std::unexpected(end.error());
                auto expression = parse_field(text.substr(index + 2, *end - index - 2), depth + 1);
                if (!expression)
                    return std::unexpected(expression.error());
                sequence.parts.push_back(std::move(*expression));
                index = *end + 1;
                continue;
            }
            constexpr std::array aliases{
                std::pair{'S', "session_name"}, std::pair{'W', "window_name"},
                std::pair{'I', "window_index"}, std::pair{'P', "pane_index"},
                std::pair{'D', "pane_id"},      std::pair{'F', "window_flags"},
                std::pair{'T', "pane_title"},   std::pair{'H', "host"},
                std::pair{'h', "host_short"}};
            const auto alias =
                std::ranges::find(aliases, next, &decltype(aliases)::value_type::first);
            if (alias != aliases.end()) {
                flush();
                sequence.parts.push_back(
                    std::make_unique<const Expression>(Expression::Field{alias->second}));
                index += 2;
            } else {
                literal += text[index++];
            }
        }
        flush();
        return std::make_unique<const Expression>(std::move(sequence));
    }
    /** @brief Expand only selected branches and append literal field values within the output
     * bound. */
    static Result<std::string> expand(const Expression &expression,
                                      const TmuxFormatContext &context) {
        return std::visit(/** @brief Evaluate the selected grammar alternative against captured
                             entity values. */
                          [&]<class Node>(const Node &node) -> Result<std::string> {
                              if constexpr (std::same_as<Node, Expression::Literal>)
                                  return node.text;
                              else if constexpr (std::same_as<Node, Expression::Field>) {
                                  const auto value = read_field(node.name, context);
                                  return value ? format_value_text(*value) : std::string{};
                              } else if constexpr (std::same_as<Node, Expression::Sequence>) {
                                  std::string result;
                                  for (const auto &part : node.parts) {
                                      auto expanded = expand(*part, context);
                                      if (!expanded)
                                          return std::unexpected(expanded.error());
                                      if (auto appended = append_command_output(result, *expanded);
                                          !appended)
                                          return std::unexpected(appended.error());
                                  }
                                  return result;
                              } else if constexpr (std::same_as<Node, Expression::Conditional>) {
                                  for (const auto &branch : node.branches) {
                                      const auto evaluated = expand(*branch.condition, context);
                                      if (!evaluated)
                                          return std::unexpected(evaluated.error());
                                      if (TmuxFormat::truth(*evaluated) &&
                                          (!branch.unresolved_source ||
                                           *evaluated != *branch.unresolved_source))
                                          return expand(*branch.value, context);
                                  }
                                  return node.fallback ? expand(*node.fallback, context)
                                                       : Result<std::string>{std::string{}};
                              } else {
                                  const auto left = expand(*node.left, context);
                                  if (!left)
                                      return std::unexpected(left.error());
                                  const auto right = expand(*node.right, context);
                                  if (!right)
                                      return std::unexpected(right.error());
                                  bool result = false;
                                  switch (node.operation) {
                                  case Expression::BinaryOperator::equal:
                                      result = *left == *right;
                                      break;
                                  case Expression::BinaryOperator::not_equal:
                                      result = *left != *right;
                                      break;
                                  case Expression::BinaryOperator::logical_and:
                                      result =
                                          TmuxFormat::truth(*left) && TmuxFormat::truth(*right);
                                      break;
                                  case Expression::BinaryOperator::logical_or:
                                      result =
                                          TmuxFormat::truth(*left) || TmuxFormat::truth(*right);
                                      break;
                                  }
                                  return std::string{result ? "1" : "0"};
                              }
                          },
                          expression.node);
    }

  private:
    /** @brief Locate the matching brace while preserving nested expressions and escaped delimiters.
     */
    static Result<std::size_t> closing_brace(std::string_view text, std::size_t start) {
        std::size_t depth = 1;
        for (std::size_t index = start; index < text.size(); ++index) {
            if (text[index] == '#' && index + 1 < text.size()) {
                const auto next = text[index + 1];
                if (next == '#' || next == ',' || next == '}') {
                    ++index;
                    continue;
                }
                if (next == '{') {
                    ++depth;
                    ++index;
                    continue;
                }
            }
            if (text[index] == '}' && --depth == 0)
                return index;
        }
        return std::unexpected(format_error("unterminated format variable"));
    }
    /** @brief Split top-level operands without treating escaped commas or nested fields as
     * separators. */
    static std::vector<std::string_view> operands(std::string_view text) {
        std::vector<std::string_view> result;
        std::size_t depth = 0, start = 0;
        for (std::size_t index = 0; index < text.size(); ++index) {
            if (text[index] == '#' && index + 1 < text.size()) {
                const auto next = text[index + 1];
                if (next == '#' || next == ',' || next == '}') {
                    ++index;
                    continue;
                }
                if (next == '{') {
                    ++depth;
                    ++index;
                    continue;
                }
            }
            if (text[index] == '}' && depth != 0)
                --depth;
            else if (text[index] == ',' && depth == 0) {
                result.push_back(text.substr(start, index - start));
                start = index + 1;
            }
        }
        result.push_back(text.substr(start));
        return result;
    }
    /** @brief Compile variable lookup, conditional pairs, and declared comparison operators. */
    static Parsed parse_field(std::string_view body, std::size_t depth) {
        if (depth > 32)
            return std::unexpected(format_error("format nesting exceeds 32 levels"));
        if (body.starts_with('?')) {
            const auto parts = operands(body.substr(1));
            if (parts.size() < 2)
                return std::unexpected(format_error("format condition requires a value"));
            Expression::Conditional conditional;
            for (std::size_t index = 0; index + 1 < parts.size(); index += 2) {
                const bool expand_condition = parts[index].find('#') != parts[index].npos;
                auto condition = expand_condition
                                     ? parse(parts[index], depth)
                                     : Parsed{std::make_unique<const Expression>(
                                           Expression::Field{std::string(parts[index])})};
                if (!condition)
                    return std::unexpected(condition.error());
                auto value = parse(parts[index + 1], depth);
                if (!value)
                    return std::unexpected(value.error());
                conditional.branches.push_back(
                    {std::move(*condition), std::move(*value),
                     expand_condition ? std::optional{std::string(parts[index])} : std::nullopt});
            }
            if (parts.size() % 2 != 0) {
                auto fallback = parse(parts.back(), depth);
                if (!fallback)
                    return std::unexpected(fallback.error());
                conditional.fallback = std::move(*fallback);
            }
            return std::make_unique<const Expression>(std::move(conditional));
        }
        constexpr std::array operators{std::pair{"==:", Expression::BinaryOperator::equal},
                                       std::pair{"!=:", Expression::BinaryOperator::not_equal},
                                       std::pair{"&&:", Expression::BinaryOperator::logical_and},
                                       std::pair{"||:", Expression::BinaryOperator::logical_or}};
        for (const auto &[prefix, operation] : operators) {
            if (!body.starts_with(prefix))
                continue;
            const auto parts = operands(body.substr(3));
            if (parts.size() != 2)
                return std::unexpected(format_error("format comparison requires two operands"));
            auto left = parse(parts[0], depth), right = parse(parts[1], depth);
            if (!left)
                return std::unexpected(left.error());
            if (!right)
                return std::unexpected(right.error());
            return std::make_unique<const Expression>(
                Expression::Binary{operation, std::move(*left), std::move(*right)});
        }
        if (body.find(':') != body.npos)
            return std::unexpected(format_error("unsupported format modifier"));
        return std::make_unique<const Expression>(Expression::Field{std::string(body)});
    }
};

TmuxFormat::TmuxFormat(std::unique_ptr<const Expression> expression)
    : expression_(std::move(expression)) {}
TmuxFormat::TmuxFormat(TmuxFormat &&) noexcept = default;
TmuxFormat &TmuxFormat::operator=(TmuxFormat &&) noexcept = default;
TmuxFormat::~TmuxFormat() = default;
Result<TmuxFormat> TmuxFormat::compile(std::string_view expression) {
    if (expression.size() > 65536)
        return std::unexpected(format_error("format exceeds 64 KiB"));
    auto parsed = TmuxFormatParser::parse(expression);
    if (!parsed)
        return std::unexpected(parsed.error());
    return TmuxFormat(std::move(*parsed));
}
Result<std::string> TmuxFormat::expand(const TmuxFormatContext &context) const {
    return TmuxFormatParser::expand(*expression_, context);
}
bool TmuxFormat::truth(std::string_view value) { return !value.empty() && value != "0"; }
std::vector<std::pair<std::string, FormatValue>>
TmuxFormat::fields(const TmuxFormatContext &context) {
    std::vector<std::pair<std::string, FormatValue>> result;
    if (context.hook)
        result = hook_format_fields(*context.hook);
    /** @brief Collect available field spellings while retaining the most specific context value. */
    const auto collect = [&]<class Owner>(const FormatFieldCatalog<Owner> &catalog,
                                          const std::optional<Owner> &owner) {
        if (!owner)
            return;
        for (const auto &field : catalog.fields()) {
            if (std::ranges::find(result, field.name, &decltype(result)::value_type::first) ==
                result.end()) {
                result.emplace_back(field.name, field.get(*owner));
            }
        }
    };
    collect(pane_format_fields(), context.pane);
    collect(window_format_fields(), context.window);
    collect(window_link_format_fields(), context.window_link);
    collect(session_format_fields(), context.session);
    if (context.line)
        result.emplace_back("line", FormatValue{*context.line});
    std::ranges::sort(result, {}, &decltype(result)::value_type::first);
    return result;
}
Result<void> append_command_output(std::string &output, std::string_view text) {
    if (output.size() > maximum_command_output_bytes ||
        text.size() > maximum_command_output_bytes - output.size()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "stock command output exceeds 1 MiB"});
    }
    output.append(text);
    return {};
}
std::string format_value_text(const FormatValue &value) {
    return std::visit(/** @brief Preserve identity prefixes and literal text while rendering exact
                         integer and boolean values. */
                      []<class Type>(const Type &field) -> std::string {
                          if constexpr (std::same_as<Type, SessionId>)
                              return "$" + std::to_string(field.value);
                          else if constexpr (std::same_as<Type, WindowId>)
                              return "@" + std::to_string(field.value);
                          else if constexpr (std::same_as<Type, PaneId>)
                              return "%" + std::to_string(field.value);
                          else if constexpr (std::same_as<Type, bool>)
                              return field ? "1" : "0";
                          else if constexpr (std::same_as<Type, std::uint64_t>)
                              return std::to_string(field);
                          else
                              return std::string(field);
                      },
                      value);
}
} // namespace tmux_cxx::commands
