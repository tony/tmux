#pragma once

#include "node_connection_state.hpp"

#include <napi.h>

#include <functional>
#include <optional>
#include <string_view>

namespace tmux_cxx::node_binding {
/** @brief Run native work without JavaScript handles while retaining recoverable failures. */
using NodeRequestExecution =
    std::move_only_function<std::optional<TmuxError>(std::shared_ptr<NativeRequestScope>)>;
/** @brief Materialize one typed native result only on its captured JavaScript environment. */
using NodeRequestMaterialization = std::move_only_function<Napi::Value(Napi::Env)>;

/** @brief Retain a submitted promise and its independent native cancellation route. */
struct NodeRequestSubmission {
    Napi::Promise promise;                     ///< Result delivered on the captured environment.
    std::shared_ptr<NativeRequestScope> scope; ///< Cancellation route for an owned observer read.
};

/** @brief Bound one request through native execution, captured-context settlement, and retirement.
 */
NodeRequestSubmission queue_node_request(Napi::Env env, std::shared_ptr<NodeConnectionState> owner,
                                         Napi::Object receiver, std::string_view identity,
                                         bool may_wait, Napi::Value options,
                                         const Napi::Function &add_abort_listener,
                                         NodeRequestExecution execute,
                                         NodeRequestMaterialization materialize,
                                         std::move_only_function<void()> on_settled = {});
} // namespace tmux_cxx::node_binding
