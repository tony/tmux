#pragma once

#include "key_table/default_key_binding_catalog.hpp"
#include "key_table/key_table.hpp"

#include <tmux_cxx/key_table/key_tables_snapshot.hpp>

#include <memory>
#include <vector>

namespace tmux_cxx {
/** @brief Own current key-table names and bound the objects retained by client selections. */
class ServerKeyTables {
  public:
    /** @brief Seed independent mutable tables once from validated startup definitions. */
    explicit ServerKeyTables(const key_table::DefaultKeyBindingCatalog &defaults);
    /** @brief Release named table ownership and accounting references. */
    ~ServerKeyTables();
    /** @brief Prevent duplicating the owner that accounts for retained table identities. */
    ServerKeyTables(const ServerKeyTables &) = delete;
    /** @brief Preserve this server's name mappings and retained-client accounting. */
    ServerKeyTables &operator=(const ServerKeyTables &) = delete;
    /** @brief Borrow the server's mutable table owner for one serialized operation. */
    static ServerKeyTables &borrow(Server &server) noexcept;
    /** @brief Borrow the server's current table owner without allowing mutation. */
    static const ServerKeyTables &borrow(const Server &server) noexcept;
    /** @brief Retain a currently named object; absence never creates or restores a table. */
    std::shared_ptr<key_table::KeyTable> find(std::string_view name) const noexcept;
    /** @brief Retain a routing table, creating an empty object when its name was removed. */
    Result<std::shared_ptr<key_table::KeyTable>> get_or_create(std::string_view name);
    /** @brief Replace one complete body atomically after validating names, notes, and aggregate
     * limits. */
    Result<void> bind(std::string_view name, key_table::KeyCode key, commands::CommandList commands,
                      std::optional<std::string> note = std::nullopt);
    /** @brief Remove a key; empty custom objects lose their name but retain selected client
     * ownership. */
    Result<bool> unbind(std::string_view name, key_table::KeyCode key);
    /** @brief Retain removed identity and prepared root until the caller resets affected clients.
     */
    struct Removal {
        std::shared_ptr<key_table::KeyTable> removed; ///< Absent when the name did not exist.
        std::shared_ptr<key_table::KeyTable>
            root; ///< Prepared fallback when clients require reset.
    };
    /** @brief Remove a name after preparing required fallback state; caller immediately resets
     * selected clients. */
    Result<Removal> remove(std::string_view name, bool reset_clients);
    /** @brief Inspect current names without exposing detached objects or mutable entity pointers.
     */
    KeyTablesSnapshot snapshot(std::string server_instance) const;
    /** @brief Report whether a currently named table binds one normalized key. */
    bool contains(std::string_view name, key_table::KeyCode key) const noexcept;
    /** @brief Recreate a removed mode table empty, then admit its key without interactive fallback.
     */
    Result<std::optional<key_table::KeyBindingEffect>>
    invoke(std::string_view name, key_table::KeyCode key,
           key_table::KeyBindingInvocation &invocation);

  private:
    using NamedTables = std::map<std::string, std::shared_ptr<key_table::KeyTable>, std::less<>>;
    ///< Server ownership is distinct from clients retaining an unregistered object.
    /** @brief Validate candidate storage, counting client-retained objects and excluding replaced
     * contents. */
    Result<void> validate(const key_table::KeyTable *replaced,
                          const key_table::KeyTable *candidate) const;
    /** @brief Publish a newly named object after all allocations and limit checks succeed. */
    Result<void> publish(std::shared_ptr<key_table::KeyTable> table);
    /** @brief Drop expired accounting references before reserving one additional table slot. */
    void prepare_retention();
    NamedTables named_; ///< Current names, each pointing to one independently retained object.
    std::vector<std::weak_ptr<key_table::KeyTable>> retained_;
    ///< One accounting reference per live or expired object; never owns a table.
};
} // namespace tmux_cxx
