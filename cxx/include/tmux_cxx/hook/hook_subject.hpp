#pragma once

#include <tmux_cxx/identity.hpp>

#include <string>
#include <variant>
#include <vector>

namespace tmux_cxx {
/** @brief Preserve session facts independently of its later name or continued existence.
 * @ingroup hooks */
struct SessionHookSubject {
    /** @brief Session whose committed change produced the event. */
    SessionId id;
    /** @brief Name captured at that change. */
    std::string name;
};
/** @brief Preserve shared-window facts independently of its memberships and later name.
 * @ingroup hooks */
struct WindowHookSubject {
    /** @brief Shared window whose state changed. */
    WindowId id;
    /** @brief Window name at the committed change. */
    std::string name;
};
/** @brief Preserve a pane identity and its shared window's event-time facts.
 * @ingroup hooks */
struct PaneHookSubject {
    /** @brief Pane whose mode changed. */
    PaneId id;
    /** @brief Shared window captured without borrowing its lifetime. */
    WindowHookSubject window;
};
/** @brief Mark explicit firing, which supplies no entity-event or command-argument facts.
 * @ingroup hooks */
struct ExplicitHookSubject {};
/** @brief Copy one parsed command flag without losing repeated occurrences or byte values.
 * @ingroup hooks */
struct HookCommandFlag {
    /** @brief Case-sensitive ASCII letter or digit. */
    char name;
    /** @brief Occurrences, including repeated valueless flags. */
    std::uint32_t count;
    std::vector<std::string>
        /** @brief Exact value bytes in input order; empty for presence flags. */
        values;
};
/** @brief Copy the command facts used by hook formats independently of parser storage.
 * @ingroup hooks */
struct CommandHookSnapshot {
    /** @brief Canonical command spelling after alias resolution. */
    std::string name;
    /** @brief Present flags in ASCII spelling order. */
    std::vector<HookCommandFlag> flags;
    /** @brief Exact positional argument bytes after flag parsing. */
    std::vector<std::string> arguments;
};
/** @brief Copy trigger facts without retaining commands, parser storage, or live entities.
 * @ingroup hooks */
using HookSubjectSnapshot = std::variant<SessionHookSubject, WindowHookSubject, PaneHookSubject,
                                         CommandHookSnapshot, ExplicitHookSubject>;
} // namespace tmux_cxx
