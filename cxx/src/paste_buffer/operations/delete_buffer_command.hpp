#pragma once

#include "commands/command_description.hpp"
#include "paste_buffer/paste_buffer.hpp"
#include <tmux_cxx/paste_buffer/operations/delete_paste_buffer.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate the supported stock delete-buffer subset into DeletePasteBuffer. */
struct DeleteBufferCommand {
    using Request = DeletePasteBuffer::Request; ///< @copybrief DeletePasteBuffer::Request
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"deleteb"};
    static constexpr std::array operations{
        DeletePasteBuffer::description.id}; ///< Required native operation.
    /** @brief Deletion limits shared with the paste-buffer store. */
    static constexpr std::array<std::string_view, 2> notes{
        paste_buffer_name_support,
        "delete-buffer requires one explicit buffer name; other flags are unsupported"};
    /** @brief Borrowed spellings and the required paste-buffer operation identity. */
    static constexpr commands::CommandDescription description{.name = "delete-buffer",
                                                              .syntax = "delete-buffer -b name",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    /** @brief Require one explicit buffer name. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Delete through the shared paste-buffer operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
