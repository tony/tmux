#include "hook/hook_native_codec.hpp"

#include "commands/command_limits.hpp"
#include "hook/hook_description.hpp"
#include "hook/hook_limits.hpp"
#include "text/utf8.hpp"

#include <algorithm>
#include <stdexcept>

namespace tmux_cxx::protocol::native {
namespace {
/** @brief Keep native owner tags stable independently of the C++ variant's alternative order. */
enum class HookOwnerTag : std::uint16_t {
    global_session = 0,
    global_window = 1,
    session = 2,
    window = 3,
    pane = 4,
};
/** @brief Charge copied inspection text and its terminator against the remaining snapshot budget.
 */
std::string read_hook_text(NativePayloadReader &reader, std::size_t &remaining) {
    auto text = reader.string();
    if (text.size() >= remaining)
        throw std::invalid_argument("hook snapshot text exceeds its bound");
    remaining -= text.size() + 1;
    return text;
}
/** @brief Reject empty entity identities in snapshots without consulting live server state. */
bool valid_snapshot_owner(HookOwner owner) {
    return std::visit(
        /** @brief Validate the identity carried by each closed owner alternative. */
        [](auto value) {
            using Owner = decltype(value);
            if constexpr (std::same_as<Owner, SessionHooks>)
                return value.session.value != 0;
            else if constexpr (std::same_as<Owner, WindowHooks>)
                return value.window.value != 0;
            else if constexpr (std::same_as<Owner, PaneHooks>)
                return value.pane.value != 0;
            else
                return true;
        },
        owner);
}
} // namespace

void write_hook_owner(NativePayloadWriter &writer, HookOwner owner) {
    if (std::holds_alternative<GlobalSessionHooks>(owner)) {
        writer.u16(static_cast<std::uint16_t>(HookOwnerTag::global_session));
    } else if (std::holds_alternative<GlobalWindowHooks>(owner)) {
        writer.u16(static_cast<std::uint16_t>(HookOwnerTag::global_window));
    } else if (const auto *session = std::get_if<SessionHooks>(&owner)) {
        writer.u16(static_cast<std::uint16_t>(HookOwnerTag::session));
        writer.u64(session->session.value);
    } else if (const auto *window = std::get_if<WindowHooks>(&owner)) {
        writer.u16(static_cast<std::uint16_t>(HookOwnerTag::window));
        writer.u64(window->window.value);
    } else {
        writer.u16(static_cast<std::uint16_t>(HookOwnerTag::pane));
        writer.u64(std::get<PaneHooks>(owner).pane.value);
    }
}

HookOwner read_hook_owner(NativePayloadReader &reader) {
    switch (static_cast<HookOwnerTag>(reader.u16())) {
    case HookOwnerTag::global_session:
        return GlobalSessionHooks{};
    case HookOwnerTag::global_window:
        return GlobalWindowHooks{};
    case HookOwnerTag::session:
        return SessionHooks{SessionId{reader.u64()}};
    case HookOwnerTag::window:
        return WindowHooks{WindowId{reader.u64()}};
    case HookOwnerTag::pane:
        return PaneHooks{PaneId{reader.u64()}};
    default:
        throw std::invalid_argument("unknown hook owner tag");
    }
}

void write_hook_table_snapshot(NativePayloadWriter &writer, const HookTableSnapshot &snapshot) {
    writer.string(snapshot.server_instance);
    write_hook_owner(writer, snapshot.owner);
    writer.u32(static_cast<std::uint32_t>(snapshot.hooks.size()));
    for (const auto &hook : snapshot.hooks) {
        writer.string(hook.name);
        writer.u16(static_cast<std::uint16_t>(hook.scope));
        writer.u16(hook.members.has_value());
        if (!hook.members)
            continue;
        writer.u32(static_cast<std::uint32_t>(hook.members->size()));
        for (const auto &member : *hook.members) {
            writer.u32(member.index);
            writer.u32(static_cast<std::uint32_t>(member.commands.size()));
            for (const auto &command : member.commands) {
                writer.string(command.name);
                writer.u32(static_cast<std::uint32_t>(command.arguments.size()));
                for (const auto &argument : command.arguments)
                    writer.string(argument);
            }
        }
    }
}

HookTableSnapshot read_hook_table_snapshot(NativePayloadReader &reader) {
    HookTableSnapshot snapshot{reader.string(), read_hook_owner(reader), {}};
    if (snapshot.server_instance.empty() || !valid_snapshot_owner(snapshot.owner))
        throw std::invalid_argument("invalid hook snapshot owner");
    const auto hook_count = reader.u32();
    if (hook_count > hook_catalog_name_limit || hook_count > reader.remaining().size() / 8)
        throw std::invalid_argument("invalid hook declaration count");
    std::size_t members_remaining = hook_table_member_limit;
    std::size_t commands_remaining = hook_table_command_limit;
    std::size_t text_remaining = hook_table_byte_limit;
    snapshot.hooks.reserve(hook_count);
    for (std::uint32_t h = 0; h < hook_count; ++h) {
        auto name = reader.string();
        const auto scope = reader.u16();
        if (scope > static_cast<std::uint16_t>(HookScope::pane))
            throw std::invalid_argument("unknown hook scope");
        HookSnapshot hook{std::move(name), static_cast<HookScope>(scope), std::nullopt};
        if (!valid_hook_name(hook.name) || !hook_owner_accepts_scope(snapshot.owner, hook.scope) ||
            std::ranges::find(snapshot.hooks, hook.name, &HookSnapshot::name) !=
                snapshot.hooks.end())
            throw std::invalid_argument("invalid hook declaration name or scope");
        const auto present = reader.u16();
        if (present > 1)
            throw std::invalid_argument("invalid hook member presence");
        if (present != 0) {
            if (hook.name.size() >= text_remaining)
                throw std::invalid_argument("hook snapshot names exceed their bound");
            text_remaining -= hook.name.size() + 1;
            const auto member_count = reader.u32();
            if (member_count > members_remaining || member_count > reader.remaining().size() / 8)
                throw std::invalid_argument("invalid hook member count");
            members_remaining -= member_count;
            hook.members.emplace();
            hook.members->reserve(member_count);
            for (std::uint32_t m = 0; m < member_count; ++m) {
                HookMemberSnapshot member{reader.u32(), {}};
                if (!hook.members->empty() && member.index <= hook.members->back().index)
                    throw std::invalid_argument("hook member indices are not strictly increasing");
                const auto command_count = reader.u32();
                if (command_count > commands_remaining ||
                    command_count > reader.remaining().size() / 8)
                    throw std::invalid_argument("invalid hook command count");
                commands_remaining -= command_count;
                std::size_t arguments_remaining = commands::command_group_argument_limit;
                member.commands.reserve(command_count);
                for (std::uint32_t c = 0; c < command_count; ++c) {
                    CommandSnapshot command{read_hook_text(reader, text_remaining), {}};
                    if (command.name.empty() || !text::valid_utf8(command.name) ||
                        command.name.contains('\0'))
                        throw std::invalid_argument("invalid hook command name");
                    const auto argument_count = reader.u32();
                    if (arguments_remaining == 0 || argument_count >= arguments_remaining ||
                        argument_count > reader.remaining().size() / 4)
                        throw std::invalid_argument("invalid hook argument count");
                    arguments_remaining -= argument_count + 1;
                    command.arguments.reserve(argument_count);
                    for (std::uint32_t a = 0; a < argument_count; ++a)
                        command.arguments.push_back(read_hook_text(reader, text_remaining));
                    member.commands.push_back(std::move(command));
                }
                hook.members->push_back(std::move(member));
            }
        }
        snapshot.hooks.push_back(std::move(hook));
    }
    return snapshot;
}
} // namespace tmux_cxx::protocol::native
