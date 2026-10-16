#pragma once

#include "commands/command_list.hpp"
#include "hook/hook_description.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
inline constexpr std::size_t hook_table_name_limit =
    128; ///< Maximum overrides, including empty arrays.
inline constexpr std::size_t hook_table_member_limit =
    256; ///< Maximum indexed bodies across one owner's hooks.
inline constexpr std::size_t hook_table_command_limit =
    1024; ///< Maximum stored commands across one owner's hooks.
inline constexpr std::size_t hook_table_byte_limit =
    256U * 1024U; ///< Maximum name and argument bytes, including terminators, per owner.

/** @brief Own bounded local hook assignments independently of inheritance lookup and execution. */
class HookTable {
  public:
    using Members = std::map<std::uint32_t, commands::CommandList>;
    ///< Numeric members retain reusable definitions, including explicitly empty command lists.
    /** @brief Borrow this owner's override, distinguishing absence from an empty array.
     * @details Valid until this hook changes or the table is assigned, moved, or destroyed.
     */
    const Members *local(std::string_view name) const noexcept;
    /** @brief Replace one complete override; absent commands create an empty array.
     * @details Rejection preserves every existing assignment; present empty commands occupy index
     * zero.
     */
    Result<void> replace(std::string_view name, std::optional<commands::CommandList> commands);
    /** @brief Append a validated body at the first unused index without inheriting parent members.
     */
    Result<std::uint32_t> append(std::string_view name, commands::CommandList commands);
    /** @brief Replace one numeric member while preserving the owner's other members. */
    Result<void> set_member(std::string_view name, std::uint32_t index,
                            commands::CommandList commands);
    /** @brief Remove one local member; the remaining empty array still hides inherited assignments.
     */
    bool remove_member(std::string_view name, std::uint32_t index) noexcept;
    /** @brief Remove the complete local override so owner lookup can inherit again. */
    bool unset(std::string_view name) noexcept;

  private:
    /** @brief Validate complete owner storage before publishing one prepared replacement array. */
    Result<void> store(std::string_view name, Members members);
    std::map<std::string, Members, std::less<>>
        hooks_; ///< Explicit overrides without borrowed owner links.
};
} // namespace tmux_cxx
