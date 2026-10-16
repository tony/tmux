#pragma once

#include "hook/hook_invocation.hpp"

namespace tmux_cxx {
/** @brief Retain committed subject facts while deferring target and assignment selection. */
struct HookEvent {
    HookInvocation facts; ///< Captured entity event with a target revalidated at delivery.
    /** @brief Select live assignments and insert their members with one independent hook context.
     * @pre The invocation belongs to this event's server-queue item.
     */
    Result<void> deliver(commands::CommandInvocation &invocation) const;
};
} // namespace tmux_cxx
