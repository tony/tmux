#include "key_table/register_operations.hpp"

#include <tmux_cxx/key_table/operations/bind_key.hpp>
#include <tmux_cxx/key_table/operations/read_key_tables.hpp>
#include <tmux_cxx/key_table/operations/remove_key_table.hpp>
#include <tmux_cxx/key_table/operations/unbind_key.hpp>

namespace tmux_cxx {
Result<void> register_key_table_operations(protocol::native::OperationRegistry &registry) {
    if (auto registered = registry.add<BindKey>(); !registered)
        return registered;
    if (auto registered = registry.add<UnbindKey>(); !registered)
        return registered;
    if (auto registered = registry.add<RemoveKeyTable>(); !registered)
        return registered;
    return registry.add<ReadKeyTables>();
}
} // namespace tmux_cxx
