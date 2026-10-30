#include "key_table/server_key_tables.hpp"

#include "key_table/key_name.hpp"
#include "key_table/key_table_limits.hpp"
#include "text/utf8.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Validate a bounded table name before lookup or publication. */
Result<void> validate_table_name(std::string_view name) {
    if (name.empty() || name.size() > key_table::maximum_table_name_bytes ||
        name.find('\0') != name.npos || !text::valid_utf8(name))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid key table name"});
    return {};
}
/** @brief Account for all live definitions, including objects retained only by client selections.
 */
struct KeyTableUsage {
    std::size_t tables = 0;    ///< Count each object once, irrespective of its owners.
    std::size_t bindings = 0;  ///< Complete binding bodies.
    std::size_t commands = 0;  ///< Retained commands, including repeated definition references.
    std::size_t arguments = 0; ///< Command names and arguments.
    std::size_t bytes = 0;     ///< Names, notes, and conservative command retention charges.
    /** @brief Add one candidate table, rejecting the first exceeded aggregate limit. */
    Result<void> add(const key_table::KeyTable &table) {
        using namespace key_table;
        if (++tables > maximum_tables || table.bindings().size() > maximum_bindings - bindings)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "key table count limit reached"});
        bindings += table.bindings().size();
        bytes += table.name().size() + 1;
        if (bytes > maximum_retained_bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "key table byte limit reached"});
        for (const auto &[key, binding] : table.bindings()) {
            (void)key;
            if (binding.commands.size() > maximum_commands - commands)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "key table command limit reached"});
            commands += binding.commands.size();
            const auto note_bytes = binding.note ? binding.note->size() + 1 : 0;
            if (note_bytes > maximum_retained_bytes - bytes)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "key table byte limit reached"});
            bytes += note_bytes;
            if (binding.commands.retained_bytes() > maximum_retained_bytes - bytes)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "key table byte limit reached"});
            bytes += binding.commands.retained_bytes();
            for (const auto &command : binding.commands.entries()) {
                const auto count = command.definition.arguments().size() + 1;
                if (count > maximum_arguments - arguments)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::backpressure, "key table argument limit reached"});
                arguments += count;
            }
        }
        return {};
    }
};
} // namespace

ServerKeyTables::ServerKeyTables(const key_table::DefaultKeyBindingCatalog &defaults) {
    // Stock root has unsupported mouse defaults; retain only their table-lifetime consequence.
    named_.emplace("root", std::make_shared<key_table::KeyTable>("root", true));
    for (const auto &binding : defaults.bindings()) {
        const auto &description = binding.description;
        auto &table = named_[std::string(description.table)];
        if (!table)
            table = std::make_shared<key_table::KeyTable>(std::string(description.table), true);
        table->bindings_.emplace(
            description.key,
            key_table::KeyBinding{description.key, binding.commands, std::nullopt});
    }
    for (const auto &[name, table] : named_) {
        (void)name;
        retained_.emplace_back(table);
    }
    if (const auto valid = validate(nullptr, nullptr); !valid)
        throw std::runtime_error(valid.error().message);
}

std::shared_ptr<key_table::KeyTable> ServerKeyTables::find(std::string_view name) const noexcept {
    const auto entry = named_.find(name);
    return entry == named_.end() ? nullptr : entry->second;
}
ServerKeyTables::~ServerKeyTables() = default;
Result<std::shared_ptr<key_table::KeyTable>> ServerKeyTables::get_or_create(std::string_view name) {
    if (auto valid = validate_table_name(name); !valid)
        return std::unexpected(valid.error());
    if (auto table = find(name))
        return table;
    auto table = std::make_shared<key_table::KeyTable>(std::string(name));
    if (auto stored = publish(table); !stored)
        return std::unexpected(stored.error());
    return table;
}
Result<void> ServerKeyTables::validate(const key_table::KeyTable *replaced,
                                       const key_table::KeyTable *candidate) const {
    KeyTableUsage usage;
    if (candidate) {
        if (auto valid = usage.add(*candidate); !valid)
            return valid;
    }
    for (const auto &reference : retained_) {
        const auto table = reference.lock();
        if (table && table.get() != replaced) {
            if (auto valid = usage.add(*table); !valid)
                return valid;
        }
    }
    return {};
}
void ServerKeyTables::prepare_retention() {
    std::erase_if(
        retained_,
        /** @brief Forget accounting references whose last server or client owner has departed. */
        [](const auto &reference) { return reference.expired(); });
    retained_.reserve(retained_.size() + 1);
}
Result<void> ServerKeyTables::publish(std::shared_ptr<key_table::KeyTable> table) {
    if (auto valid = validate(nullptr, table.get()); !valid)
        return valid;
    prepare_retention();
    named_.emplace(table->name_, table);
    retained_.emplace_back(table);
    return {};
}
Result<void> ServerKeyTables::bind(std::string_view name, key_table::KeyCode key,
                                   commands::CommandList commands,
                                   std::optional<std::string> note) {
    if (auto valid = validate_table_name(name); !valid)
        return valid;
    if (note && (note->size() > key_table::maximum_note_bytes || note->find('\0') != note->npos ||
                 !text::valid_utf8(*note)))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid key binding note"});
    const auto parsed_key = key_table::parse_key_name(key_table::key_name(key));
    if (!parsed_key || *parsed_key != key || commands.size() == 0)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "key binding requires a supported key and command body"});
    const auto existing = find(name);
    auto candidate = std::make_shared<key_table::KeyTable>(std::string(name));
    if (existing)
        candidate->bindings_ = existing->bindings_;
    candidate->bindings_.insert_or_assign(
        key, key_table::KeyBinding{key, std::move(commands), std::move(note)});
    if (!existing)
        return publish(std::move(candidate));
    if (auto valid = validate(existing.get(), candidate.get()); !valid)
        return valid;
    existing->bindings_.swap(candidate->bindings_);
    return {};
}
Result<bool> ServerKeyTables::unbind(std::string_view name, key_table::KeyCode key) {
    if (auto valid = validate_table_name(name); !valid)
        return std::unexpected(valid.error());
    const auto table = named_.find(name);
    if (table == named_.end() || table->second->bindings_.erase(key) == 0)
        return false;
    if (table->second->bindings_.empty() && !table->second->default_history_)
        named_.erase(table);
    return true;
}
Result<ServerKeyTables::Removal> ServerKeyTables::remove(std::string_view name,
                                                         bool reset_clients) {
    if (auto valid = validate_table_name(name); !valid)
        return std::unexpected(valid.error());
    auto removed = find(name);
    if (!removed)
        return Removal{};
    auto root = reset_clients && name != "root" ? find("root") : nullptr;
    const bool create_root = reset_clients && !root;
    if (create_root)
        root = std::make_shared<key_table::KeyTable>("root");
    if (auto valid = validate(removed.get(), create_root ? root.get() : nullptr); !valid)
        return std::unexpected(valid.error());
    auto candidate = named_;
    candidate.erase(candidate.find(name));
    if (create_root) {
        candidate.emplace("root", root);
        prepare_retention();
    }
    named_.swap(candidate);
    if (create_root)
        retained_.emplace_back(root);
    return Removal{std::move(removed), std::move(root)};
}
KeyTablesSnapshot ServerKeyTables::snapshot(std::string server_instance) const {
    KeyTablesSnapshot snapshot{std::move(server_instance), {}};
    snapshot.tables.reserve(named_.size());
    for (const auto &[name, table] : named_) {
        KeyTableSnapshot copied{name, {}};
        copied.bindings.reserve(table->bindings_.size());
        for (const auto &[key, binding] : table->bindings_) {
            KeyBindingSnapshot definition{key_table::key_name(key), binding.note, {}};
            for (const auto &entry : binding.commands.entries()) {
                const auto arguments = entry.definition.arguments();
                definition.commands.push_back(
                    {std::string(entry.definition.name()), {arguments.begin(), arguments.end()}});
            }
            copied.bindings.push_back(std::move(definition));
        }
        snapshot.tables.push_back(std::move(copied));
    }
    return snapshot;
}
bool ServerKeyTables::contains(std::string_view name, key_table::KeyCode key) const noexcept {
    const auto table = find(name);
    return table && table->contains(key);
}
Result<std::optional<key_table::KeyBindingEffect>>
ServerKeyTables::invoke(std::string_view name, key_table::KeyCode key,
                        key_table::KeyBindingInvocation &invocation) {
    const auto table = get_or_create(name);
    if (!table)
        return std::unexpected(table.error());
    return (*table)->invoke(key, invocation);
}
} // namespace tmux_cxx
