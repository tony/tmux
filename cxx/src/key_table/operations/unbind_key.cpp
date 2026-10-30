#include <tmux_cxx/key_table/operations/unbind_key.hpp>

#include "key_table/key_name.hpp"
#include "key_table/server_key_tables.hpp"
#include "protocol/native/framing.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<bool> Server::unbind_key(std::string_view table, std::string_view key) {
    const auto parsed_key = key_table::parse_key_name(key);
    if (!parsed_key)
        return std::unexpected(parsed_key.error());
    return ServerKeyTables::borrow(*this).unbind(table, *parsed_key);
}

UnbindKey::Request UnbindKey::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string(), reader.string()};
}

Result<UnbindKey::Response> UnbindKey::execute(Server &server, Request request) {
    return server.unbind_key(request.table, request.key);
}

protocol::native::OperationReply UnbindKey::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.u16(response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
