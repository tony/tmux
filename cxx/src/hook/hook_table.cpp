/*
 * Copyright (c) 2008 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "hook/hook_table.hpp"

#include <utility>

namespace tmux_cxx {
const HookTable::Members *HookTable::local(std::string_view name) const noexcept {
    const auto entry = hooks_.find(name);
    return entry == hooks_.end() ? nullptr : &entry->second;
}

Result<void> HookTable::replace(std::string_view name,
                                std::optional<commands::CommandList> commands) {
    Members members;
    if (commands)
        members.emplace(0, std::move(*commands));
    return store(name, std::move(members));
}

Result<std::uint32_t> HookTable::append(std::string_view name, commands::CommandList commands) {
    const auto *existing = local(name);
    Members members = existing ? *existing : Members{};
    std::uint32_t index = 0;
    for (const auto &[occupied, body] : members) {
        if (occupied != index)
            break;
        ++index;
    }
    members.emplace(index, std::move(commands));
    if (auto stored = store(name, std::move(members)); !stored)
        return std::unexpected(stored.error());
    return index;
}

Result<void> HookTable::set_member(std::string_view name, std::uint32_t index,
                                   commands::CommandList commands) {
    const auto *existing = local(name);
    Members members = existing ? *existing : Members{};
    members.insert_or_assign(index, std::move(commands));
    return store(name, std::move(members));
}

bool HookTable::remove_member(std::string_view name, std::uint32_t index) noexcept {
    const auto entry = hooks_.find(name);
    return entry != hooks_.end() && entry->second.erase(index) != 0;
}

bool HookTable::unset(std::string_view name) noexcept {
    const auto entry = hooks_.find(name);
    if (entry == hooks_.end())
        return false;
    hooks_.erase(entry);
    return true;
}

Result<void> HookTable::store(std::string_view name, Members members) {
    if (name.empty() || name.size() > hook_name_byte_limit || name.find('\0') != name.npos)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid stored hook name"});
    std::size_t names = 0;
    std::size_t member_count = 0;
    std::size_t command_count = 0;
    std::size_t bytes = 0;
    /** @brief Account for a candidate owner table before any accepted assignment changes. */
    const auto charge = [&](std::string_view hook, const Members &bodies) -> Result<void> {
        if (names == hook_table_name_limit)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "hook table name limit reached"});
        ++names;
        if (bodies.size() > hook_table_member_limit - member_count)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "hook table member limit reached"});
        member_count += bodies.size();
        if (hook.size() + 1 > hook_table_byte_limit - bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "hook table byte limit reached"});
        bytes += hook.size() + 1;
        for (const auto &[index, body] : bodies) {
            if (body.size() > hook_table_command_limit - command_count)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "hook table command limit reached"});
            command_count += body.size();
            if (body.argument_bytes() > hook_table_byte_limit - bytes)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "hook table byte limit reached"});
            bytes += body.argument_bytes();
        }
        return {};
    };
    if (auto charged = charge(name, members); !charged)
        return charged;
    for (const auto &[other_name, other_members] : hooks_) {
        if (other_name != name) {
            if (auto charged = charge(other_name, other_members); !charged)
                return charged;
        }
    }
    const auto existing = hooks_.find(name);
    if (existing != hooks_.end())
        existing->second.swap(members);
    else
        hooks_.emplace(std::string(name), std::move(members));
    return {};
}
} // namespace tmux_cxx
