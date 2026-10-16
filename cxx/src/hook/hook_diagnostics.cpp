#include "hook/hook_diagnostics.hpp"

#include <limits>

namespace tmux_cxx {
void HookDiagnostics::retain(const HookEvent &event, TmuxError error) {
    auto bytes = event.text_bytes();
    const auto available = hook_diagnostic_byte_limit - bytes_;
    bool fits = records_.size() < hook_diagnostic_count_limit && bytes <= available;
    for (const auto text : {std::string_view(error.message), std::string_view(error.operation),
                            std::string_view(error.server_instance)}) {
        if (!fits || text.size() >= available - bytes) {
            fits = false;
            break;
        }
        bytes += text.size() + 1;
    }
    if (!fits) {
        if (discarded_ != std::numeric_limits<std::uint64_t>::max())
            ++discarded_;
        return;
    }
    records_.push_back({event, std::move(error)});
    bytes_ += bytes;
}
} // namespace tmux_cxx
