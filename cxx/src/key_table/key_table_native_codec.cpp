#include "key_table/key_table_native_codec.hpp"

#include "commands/command_limits.hpp"
#include "key_table/key_name.hpp"
#include "key_table/key_table_limits.hpp"
#include "text/utf8.hpp"

#include <stdexcept>

namespace tmux_cxx::protocol::native {
namespace {
/** @brief Track aggregate allocations independently of untrusted wire counts. */
struct SnapshotBudget {
    std::size_t bindings = key_table::maximum_bindings; ///< Remaining binding definitions.
    std::size_t commands = key_table::maximum_commands; ///< Remaining command definitions.
    std::size_t arguments =
        key_table::maximum_arguments; ///< Remaining command names and arguments.
    std::size_t text =
        key_table::maximum_retained_bytes; ///< Remaining names, notes, and body bytes.
};

/** @brief Charge each copied text field and its terminator before retaining it. */
std::string read_key_table_text(NativePayloadReader &reader, std::size_t &remaining) {
    auto value = reader.string();
    if (value.size() >= remaining)
        throw std::invalid_argument("key-table snapshot text exceeds its bound");
    remaining -= value.size() + 1;
    return value;
}

/** @brief Admit bounded UTF-8 metadata while preserving arbitrary command argument bytes. */
bool valid_key_table_text(std::string_view value, std::size_t maximum, bool allow_empty = false) {
    return (allow_empty || !value.empty()) && value.size() <= maximum && !value.contains('\0') &&
           text::valid_utf8(value);
}

/** @brief Decode one bounded body in execution order without resolving live commands or targets. */
std::vector<CommandSnapshot> read_key_commands(NativePayloadReader &reader,
                                               SnapshotBudget &budget) {
    const auto count = reader.u32();
    if (count == 0 || count > budget.commands || count > reader.remaining().size() / 8)
        throw std::invalid_argument("invalid key binding command count");
    budget.commands -= count;
    std::size_t body_arguments = commands::command_group_argument_limit;
    std::vector<CommandSnapshot> commands;
    commands.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        CommandSnapshot command{read_key_table_text(reader, budget.text), {}};
        if (command.name.empty() || command.name.contains('\0') || !text::valid_utf8(command.name))
            throw std::invalid_argument("invalid key binding command name");
        const auto argument_count = reader.u32();
        if (argument_count >= body_arguments || argument_count >= budget.arguments ||
            argument_count > reader.remaining().size() / 4)
            throw std::invalid_argument("invalid key binding argument count");
        body_arguments -= argument_count + 1;
        budget.arguments -= argument_count + 1;
        command.arguments.reserve(argument_count);
        for (std::uint32_t argument = 0; argument < argument_count; ++argument)
            command.arguments.push_back(read_key_table_text(reader, budget.text));
        commands.push_back(std::move(command));
    }
    return commands;
}

/** @brief Decode one table's canonical, strictly ordered keys and bounded optional notes. */
std::vector<KeyBindingSnapshot> read_key_bindings(NativePayloadReader &reader,
                                                  SnapshotBudget &budget) {
    const auto count = reader.u32();
    if (count > budget.bindings || count > reader.remaining().size() / 10)
        throw std::invalid_argument("invalid key binding count");
    budget.bindings -= count;
    std::vector<KeyBindingSnapshot> bindings;
    bindings.reserve(count);
    std::optional<key_table::KeyCode> previous;
    for (std::uint32_t index = 0; index < count; ++index) {
        KeyBindingSnapshot binding{reader.string(), std::nullopt, {}};
        const auto key = key_table::parse_key_name(binding.key);
        if (!key || key_table::key_name(*key) != binding.key || (previous && *key <= *previous))
            throw std::invalid_argument("invalid or unordered key binding identity");
        previous = *key;
        const auto present = reader.u16();
        if (present > 1)
            throw std::invalid_argument("invalid key binding note presence");
        if (present != 0) {
            binding.note = read_key_table_text(reader, budget.text);
            if (!valid_key_table_text(*binding.note, key_table::maximum_note_bytes, true))
                throw std::invalid_argument("invalid key binding note");
        }
        binding.commands = read_key_commands(reader, budget);
        bindings.push_back(std::move(binding));
    }
    return bindings;
}
} // namespace

void write_key_tables_snapshot(NativePayloadWriter &writer, const KeyTablesSnapshot &snapshot) {
    writer.string(snapshot.server_instance);
    writer.u32(static_cast<std::uint32_t>(snapshot.tables.size()));
    for (const auto &table : snapshot.tables) {
        writer.string(table.name);
        writer.u32(static_cast<std::uint32_t>(table.bindings.size()));
        for (const auto &binding : table.bindings) {
            writer.string(binding.key);
            writer.u16(binding.note.has_value());
            if (binding.note)
                writer.string(*binding.note);
            writer.u32(static_cast<std::uint32_t>(binding.commands.size()));
            for (const auto &command : binding.commands) {
                writer.string(command.name);
                writer.u32(static_cast<std::uint32_t>(command.arguments.size()));
                for (const auto &argument : command.arguments)
                    writer.string(argument);
            }
        }
    }
}

KeyTablesSnapshot read_key_tables_snapshot(NativePayloadReader &reader) {
    KeyTablesSnapshot snapshot{reader.string(), {}};
    if (snapshot.server_instance.empty() || snapshot.server_instance.contains('\0') ||
        !text::valid_utf8(snapshot.server_instance))
        throw std::invalid_argument("invalid key-table snapshot owner");
    const auto count = reader.u32();
    if (count > key_table::maximum_tables || count > reader.remaining().size() / 8)
        throw std::invalid_argument("invalid key table count");
    SnapshotBudget budget;
    snapshot.tables.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        auto name = read_key_table_text(reader, budget.text);
        if (!valid_key_table_text(name, key_table::maximum_table_name_bytes) ||
            (!snapshot.tables.empty() && name <= snapshot.tables.back().name))
            throw std::invalid_argument("invalid or unordered key table name");
        snapshot.tables.push_back({std::move(name), read_key_bindings(reader, budget)});
    }
    return snapshot;
}
} // namespace tmux_cxx::protocol::native
