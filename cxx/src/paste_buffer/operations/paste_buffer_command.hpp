#pragma once

#include "commands/command_description.hpp"
#include "paste_buffer/paste_buffer_store.hpp"
#include <tmux_cxx/paste_buffer/operations/paste_buffer_into_pane.hpp>
#include <tmux_cxx/paste_buffer/operations/paste_top_buffer.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Translate named or default stock paste into its typed pane-input operation. */
struct PasteBufferCommand {
    using Request = std::variant<PasteBufferIntoPane::Request, PasteTopBuffer::Request>;
    ///< Explicit named lookup or the newest automatic buffer.
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"pasteb"};
    static constexpr std::array operations{PasteBufferIntoPane::description.id,
                                           PasteTopBuffer::description.id};
    ///< Native operations reachable through named and default paste.
    /** @brief Store selection and input conversion shared with pane paste operations. */
    static constexpr std::array<std::string_view, 4> notes{
        paste_buffer_name_support, paste_buffer_input_support, paste_buffer_default_support,
        "paste-buffer requires an exact percent-prefixed pane and accepts an optional buffer name; "
        "delete-after, custom separators, raw paste, and bracketed paste are unsupported"};
    /** @brief Borrowed spellings and the required paste-buffer operation identity. */
    static constexpr commands::CommandDescription description{.name = "paste-buffer",
                                                              .syntax =
                                                                  "paste-buffer [-b name] -t %pane",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    /** @brief Require a percent-prefixed pane target with an optional explicit buffer name. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Queue stored bytes through the shared paste-buffer operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
