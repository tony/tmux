#include <tmux_cxx/paste_buffer/operations/paste_top_buffer.hpp>
#include <tmux_cxx/server/server.hpp>

#include "paste_buffer/pane_paste.hpp"
#include "protocol/native/framing.hpp"

namespace tmux_cxx {
Result<void> Server::paste_top_buffer(PaneId pane_id) {
    auto paste = PanePaste::prepare(*this, pane_id, std::nullopt);
    return paste ? paste->admit(*this) : Result<void>{std::unexpected(paste.error())};
}

PasteTopBuffer::Request PasteTopBuffer::read(protocol::native::NativePayloadReader &reader) {
    return {PaneId{reader.u64()}};
}

Result<PasteTopBuffer::Response> PasteTopBuffer::execute(Server &server, Request request) {
    return server.paste_top_buffer(request.pane);
}

protocol::native::OperationReply PasteTopBuffer::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
