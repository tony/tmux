#include <tmux_cxx/key_table/operations/read_key_tables.hpp>

#include "key_table/key_table_native_codec.hpp"
#include "key_table/server_key_tables.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<KeyTablesSnapshot> Server::key_tables() const {
    return ServerKeyTables::borrow(*this).snapshot(server_instance());
}

ReadKeyTables::Request ReadKeyTables::read(protocol::native::NativePayloadReader &) { return {}; }

Result<ReadKeyTables::Response> ReadKeyTables::execute(Server &server, Request) {
    return server.key_tables();
}

protocol::native::OperationReply ReadKeyTables::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    protocol::native::write_key_tables_snapshot(writer, response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
