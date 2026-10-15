#pragma once

#include <tmux_cxx/identity.hpp>

#include <array>
#include <concepts>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace tmux_cxx::commands {
/** @brief Lookup guarantees shared by captured entity format fields. */
inline constexpr std::string_view format_field_support =
    "formats support captured entity fields and aliases; unknown fields expand empty";

/** @brief Keep typed identities, exact integers, booleans, and literal text at format lookup.
 *
 * Text views borrow the supplied entity context, which must remain alive and unmodified. */
using FormatValue =
    std::variant<std::uint64_t, bool, SessionId, WindowId, PaneId, std::string, std::string_view>;
/** @brief Describe the value type available through one declared format field. */
enum class FormatValueKind { integer, boolean, session_id, window_id, pane_id, text };

/** @brief Derive field metadata from its getter's exact result type. */
template <class Value> consteval FormatValueKind format_value_kind() {
    using Type = std::remove_cvref_t<Value>;
    if constexpr (std::same_as<Type, bool>)
        return FormatValueKind::boolean;
    else if constexpr (std::unsigned_integral<Type>)
        return FormatValueKind::integer;
    else if constexpr (std::same_as<Type, SessionId>)
        return FormatValueKind::session_id;
    else if constexpr (std::same_as<Type, WindowId>)
        return FormatValueKind::window_id;
    else if constexpr (std::same_as<Type, PaneId>)
        return FormatValueKind::pane_id;
    else {
        static_assert(
            std::same_as<Type, std::string> || std::same_as<Type, std::string_view>,
            "format fields require text, unsigned integers, booleans, or tmux identities");
        return FormatValueKind::text;
    }
}
/** @brief Normalize integer widths while preserving identity types and text ownership. */
template <class Value> FormatValue format_value(Value &&value) {
    using Type = std::remove_cvref_t<Value>;
    if constexpr (std::unsigned_integral<Type> && !std::same_as<Type, bool>) {
        return static_cast<std::uint64_t>(value);
    } else {
        return std::forward<Value>(value);
    }
}

/** @brief Describe one immutable field with a getter restricted to its owning entity values. */
template <class Owner> struct FormatField {
    /** @brief Derive type metadata and erase only a stateless getter's lookup invocation. */
    template <class Getter>
    consteval FormatField(std::string_view field_name, Getter)
        : name(field_name), kind(format_value_kind<std::invoke_result_t<Getter, const Owner &>>()),
          get(+/** @brief Invoke this entity getter and retain its exact format value alternative.
                */
              [](const Owner &owner) -> FormatValue { return format_value(Getter{}(owner)); }) {
        static_assert(std::is_empty_v<Getter> && std::is_default_constructible_v<Getter>,
                      "format field getters must not retain mutable state");
    }
    std::string_view name;             ///< Borrowed immutable tmux variable spelling.
    FormatValueKind kind;              ///< Metadata derived from the typed getter.
    FormatValue (*get)(const Owner &); ///< Erasure confined to field lookup.
};

/** @brief Borrow statically declared entity fields after compile-time spelling validation. */
template <class Owner> class FormatFieldCatalog {
  public:
    /** @brief Reject empty or duplicate field spellings while constructing immutable lookup. */
    template <std::size_t Size>
    consteval explicit FormatFieldCatalog(const std::array<FormatField<Owner>, Size> &fields)
        : fields_(fields) {
        for (std::size_t index = 0; index < fields.size(); ++index) {
            if (fields[index].name.empty())
                throw "format fields require a name";
            for (std::size_t previous = 0; previous < index; ++previous) {
                if (fields[index].name == fields[previous].name)
                    throw "duplicate format field";
            }
        }
    }
    /** @brief Invoke a declared entity getter, leaving unknown variable names absent. */
    std::optional<FormatValue> read(std::string_view name, const Owner &owner) const {
        for (const auto &field : fields_) {
            if (field.name == name)
                return field.get(owner);
        }
        return std::nullopt;
    }
    /** @brief Borrow validated names and derived value types for discovery. */
    std::span<const FormatField<Owner>> fields() const { return fields_; }

  private:
    std::span<const FormatField<Owner>> fields_; ///< Immutable entity-owned declarations.
};
} // namespace tmux_cxx::commands
