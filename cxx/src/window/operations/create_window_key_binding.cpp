#include "window/operations/create_window_key_binding.hpp"

#include "window/window_size.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
CreateWindowKeyBinding::execute(key_table::KeyBindingInvocation &invocation) {
    const auto size = LatestClientWindowSize::initial_size(
        invocation.server, invocation.selection.session, invocation.client);
    if (!size)
        return std::unexpected(size.error());
    const auto created =
        CreateWindow::execute(invocation.server, {invocation.selection.session, std::nullopt,
                                                  std::nullopt, "/bin/sh", *size});
    if (!created)
        return std::unexpected(created.error());
    invocation.retry_key_on_backpressure = false;
    const auto selected = SelectWindow::execute(invocation.server, {created->id, *size});
    if (!selected)
        return std::unexpected(selected.error());
    return key_table::KeyBindingEffect::client_selection_changed;
}
} // namespace tmux_cxx
