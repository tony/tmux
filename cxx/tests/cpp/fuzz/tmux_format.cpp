#include "commands/tmux_format.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

/** @brief Fuzz bounded format grammar and deterministic expansion against literal owned session
 * values.
 *
 * Unexpected exceptions abort this isolated formatter test. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) noexcept try {
    if (size > 4096) {
        return 0;
    }
    namespace commands = tmux_cxx::commands;
    const std::string_view input(reinterpret_cast<const char *>(data), size);
    const auto format = commands::TmuxFormat::compile(input);
    if (!format) {
        return 0;
    }
    commands::TmuxFormatContext context;
    context.session = commands::SessionFormatValues{{tmux_cxx::SessionId{1}, tmux_cxx::WindowId{2},
                                                     tmux_cxx::WindowLinkId{3}, tmux_cxx::PaneId{4},
                                                     "name#{pane_id}", 1},
                                                    7,
                                                    2};
    const auto first = format->expand(context);
    const auto second = format->expand(context);
    if (first.has_value() != second.has_value()) {
        std::abort();
    }
    if (first) {
        if (*first != *second || first->size() > 1024 * 1024) {
            std::abort();
        }
    } else if (first.error().code != second.error().code) {
        std::abort();
    }
    return 0;
} catch (...) {
    std::abort();
}
