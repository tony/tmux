#pragma once

#include "commands/command_description.hpp"
#include "paste_buffer/paste_buffer_store.hpp"
#include <tmux_cxx/paste_buffer/operations/add_paste_buffer.hpp>
#include <tmux_cxx/paste_buffer/operations/set_paste_buffer.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Translate named or automatic stock storage into its typed paste-buffer operation. */
struct SetBufferCommand {
    using Request = std::variant<SetPasteBuffer::Request, AddPasteBuffer::Request>;
    ///< Explicit named storage or automatic name allocation.
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"setb"};
    static constexpr std::array operations{SetPasteBuffer::description.id,
                                           AddPasteBuffer::description.id};
    ///< Native operations reachable through named and default storage.
    /** @brief Named and automatic retention contracts borrowed from buffer storage. */
    static constexpr std::array<std::string_view, 4> notes{
        paste_buffer_name_support, paste_buffer_named_support, paste_buffer_automatic_support,
        "set-buffer stores named or automatic bytes; stock list-buffers is unsupported"};
    /** @brief Borrowed spellings and the required paste-buffer operation identity. */
    static constexpr commands::CommandDescription description{.name = "set-buffer",
                                                              .syntax =
                                                                  "set-buffer [-b name] [--] data",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    /** @brief Require one data argument with an optional explicit buffer name. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Store bytes through the shared paste-buffer operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
