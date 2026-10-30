#include <tmux_cxx/key_table/operations/bind_key.hpp>

#include "key_table/key_name.hpp"
#include "key_table/server_key_tables.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/server/server.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<void> Server::bind_key(std::string_view table, std::string_view key,
                              std::string_view command_text, std::optional<std::string_view> note) {
    const auto parsed_key = key_table::parse_key_name(key);
    if (!parsed_key)
        return std::unexpected(parsed_key.error());
    auto body = commands::CommandList::from_control_text(
        ServerApiCatalogs::borrow(*this).stock_commands, command_text);
    if (!body)
        return std::unexpected(body.error());
    return ServerKeyTables::borrow(*this).bind(table, *parsed_key, std::move(*body),
                                               note ? std::optional<std::string>{*note}
                                                    : std::nullopt);
}

BindKey::Request BindKey::read(protocol::native::NativePayloadReader &reader) {
    Request request{reader.string(), reader.string(), reader.string(), std::nullopt};
    const auto present = reader.u16();
    if (present > 1)
        throw std::invalid_argument("invalid key binding note presence");
    if (present != 0)
        request.note = reader.string();
    return request;
}

Result<BindKey::Response> BindKey::execute(Server &server, Request request) {
    return server.bind_key(request.table, request.key, request.command_text,
                           request.note ? std::optional<std::string_view>{*request.note}
                                        : std::nullopt);
}

protocol::native::OperationReply BindKey::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
