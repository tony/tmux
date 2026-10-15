#pragma once

#include "client/server_endpoint.hpp"
#include "client/server_startup.hpp"

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx {
namespace cli {
class ActionRegistry;

/** @brief Describe one registered process command-line action. */
struct ActionDescription {
    std::string_view name;       ///< Stable command-line spelling.
    std::string_view operands{}; ///< Operand synopsis following the action spelling.
    std::span<const std::string_view> aliases{}; ///< Additional lookup spellings.
    bool default_action = false;                 ///< Select this action when argv is empty.
    ServerStartPolicy start_policy = ServerStartPolicy::never; ///< Action-owned launch permission.
};

/** @brief Supply endpoint values and borrowed process IO without opening a connection. */
struct ActionInvocation {
    ServerEndpoint endpoint; ///< Resolved endpoint, independent of launch permission and framing.
    std::ostream &output;    ///< Administrative output or a test-owned substitute.
    protocol::tmux::TmuxProtocolProfile profile =
        protocol::tmux::modern_profile; ///< Framing for actions using the stock endpoint.
    int input_descriptor = 0;           ///< Borrowed terminal input; the action does not close it.
    int output_descriptor = 1;          ///< Borrowed terminal output for interactive actions.
    int error_descriptor = 2;           ///< Borrowed destination for remote command diagnostics.
    ServerStartPolicy start_policy = ServerStartPolicy::never; ///< Caller-owned launch permission.
};

/** @brief Provide immutable process-action lookup after startup registration succeeds. */
class ActionCatalog {
  public:
    /** @brief Invoke the selected action and preserve its process status independently of errors.
     */
    Result<int> invoke(ActionInvocation &invocation,
                       std::span<const std::string_view> arguments) const;
    /** @brief Write each action and its operand synopsis with a caller-owned prefix. */
    Result<void> write_usage(std::ostream &output, std::string_view prefix) const;

  private:
    friend class ActionRegistry;
    /** @brief Erase typed request handling only at immutable CLI lookup. */
    using ActionAdapter = Result<int> (*)(ActionInvocation &, std::span<const std::string_view>);
    /** @brief Pair one action spelling with its typed invocation adapter. */
    struct Entry {
        std::string_view name;           ///< Immutable command-line spelling.
        std::string_view canonical_name; ///< Description identity shared by aliases.
        std::string_view operands;       ///< Immutable operand synopsis for process help.
        ActionAdapter adapter;           ///< Typed decoder and execution entry point.
    };
    /** @brief Adopt validated actions already sorted by process spelling. */
    explicit ActionCatalog(std::vector<Entry> actions, std::string_view default_action);
    std::vector<Entry> actions_;      ///< Frozen process actions sorted by spelling.
    std::string_view default_action_; ///< Empty when the catalog requires an explicit spelling.
};

/** @brief Build the immutable catalog of entity-owned command-line adapters. */
Result<ActionCatalog> build_action_catalog();
} // namespace cli
} // namespace tmux_cxx
