#pragma once

#include <tmux_cxx/hook/hook_scope.hpp>
#include <tmux_cxx/hook/hook_subject.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <vector>

namespace tmux_cxx {
/** @brief Retain a hook's captured membership without promising those entities still exist.
 * @ingroup hooks */
struct HookTargetSnapshot {
    /** @brief Captured session owning the membership. */
    SessionId session;
    /** @brief Session-local membership at capture. */
    WindowLinkId window_link;
    /** @brief Shared window reached through that membership. */
    WindowId window;
    /** @brief Captured pane, independent of later selection. */
    PaneId pane;
};
/** @brief Copy a hook failure independently of the mutation that triggered it.
 * @ingroup hooks */
struct HookDiagnostic {
    /** @brief Supported hook name at invocation. */
    std::string hook;
    /** @brief Declared assignment and inheritance scope. */
    HookScope scope;
    /** @brief Trigger-time facts, not the failing command's live target. */
    HookSubjectSnapshot subject;
    /** @brief Candidate target captured before hook delivery. */
    std::optional<HookTargetSnapshot> target;
    /** @brief Hook failure; earlier effects remain committed. */
    TmuxError error;
};
/** @brief Copy retained failures and cumulative losses without consuming records or awaiting hooks.
 * @ingroup hooks */
struct HookDiagnosticsSnapshot {
    /** @brief Server lifetime qualifying every captured identity. */
    std::string server_instance;
    /** @brief Earliest retained failures in observation order. */
    std::vector<HookDiagnostic> records;
    /** @brief Omitted failures since startup, saturating at UINT64_MAX. */
    std::uint64_t discarded;
};
} // namespace tmux_cxx
