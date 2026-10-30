#include "hook/hook_diagnostics.hpp"
#include "server/state.hpp"
#include "text/diagnostic_text.hpp"

#include <limits>

namespace tmux_cxx {
void HookDiagnostics::record(Server &server, const HookInvocation &invocation, TmuxError error) {
    server.state_->hook_diagnostics.retain(invocation, std::move(error));
}

void HookDiagnostics::retain(const HookInvocation &invocation, TmuxError error) {
    auto bytes = invocation.text_bytes();
    const auto available = hook_diagnostic_byte_limit - bytes_;
    bool fits = records_.size() < hook_diagnostic_count_limit && bytes <= available;
    for (auto *value : {&error.message, &error.operation, &error.server_instance}) {
        std::string rendered;
        if (!fits || bytes == available ||
            !text::append_diagnostic_text(rendered, *value, available - bytes - 1)) {
            fits = false;
            break;
        }
        bytes += rendered.size() + 1;
        *value = std::move(rendered);
    }
    if (!fits) {
        if (discarded_ != std::numeric_limits<std::uint64_t>::max())
            ++discarded_;
        return;
    }
    records_.push_back({invocation, std::move(error)});
    bytes_ += bytes;
}
} // namespace tmux_cxx
