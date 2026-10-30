#include <tmux_cxx/paste_buffer/operations/paste_buffer_into_pane.hpp>
#include <tmux_cxx/server/server.hpp>

#include "paste_buffer/pane_paste.hpp"
#include "protocol/native/framing.hpp"

namespace tmux_cxx {
Result<void> Server::paste_buffer_into_pane(std::string_view name, PaneId pane_id) {
    auto paste = PanePaste::prepare(*this, pane_id, name);
    return paste ? paste->admit(*this) : Result<void>{std::unexpected(paste.error())};
}

PasteBufferIntoPane::Request
PasteBufferIntoPane::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string(), PaneId{reader.u64()}};
}

Result<PasteBufferIntoPane::Response> PasteBufferIntoPane::execute(Server &server,
                                                                   Request request) {
    return server.paste_buffer_into_pane(request.name, request.pane);
}

protocol::native::OperationReply PasteBufferIntoPane::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
