#include "node_connection_state.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx::node_binding {
/** @brief Retain connection state until the single native drain finishes on the environment thread.
 */
struct NodeConnectionState::DrainBridge {
    std::shared_ptr<NodeConnectionState>
        state; ///< Independent lifetime through control completion.
    napi_async_work work =
        nullptr; ///< Precreated work, queued once by close or environment cleanup.
    napi_async_cleanup_hook_handle cleanup = nullptr; ///< Registration removed only after drainage.
    bool queued = false; ///< JavaScript-thread guard against duplicate work admission.
};

NodeConnectionState::NodeConnectionState(Napi::Env env, std::string socket,
                                         NodeRequestLimits limits,
                                         const Napi::Function &promise_factory)
    : connection(std::make_shared<ServerConnection>(std::move(socket))),
      scheduler(std::make_shared<NodeRequestScheduler>(limits)), env_(env) {
    if (napi_create_reference(env, promise_factory, 1, &promise_factory_) != napi_ok) {
        throw Napi::Error::New(env, "cannot retain Node promise factory");
    }
}

std::shared_ptr<NodeConnectionState>
NodeConnectionState::create(Napi::Env env, std::string socket, NodeRequestLimits limits,
                            const Napi::Function &promise_factory) {
    auto state = std::shared_ptr<NodeConnectionState>(
        new NodeConnectionState(env, std::move(socket), limits, promise_factory));
    auto bridge = std::make_unique<DrainBridge>();
    bridge->state = state;
    const auto resource = Napi::Object::New(env);
    const auto name = Napi::String::New(env, "tmux-cxx:connection-close");
    if (napi_create_async_work(env, resource, name, execute_drain, complete_drain, bridge.get(),
                               &bridge->work) != napi_ok) {
        throw Napi::Error::New(env, "cannot prepare Node connection drainage");
    }
    try {
        if (napi_add_async_cleanup_hook(env, cleanup_environment, bridge.get(), &bridge->cleanup) !=
            napi_ok) {
            throw Napi::Error::New(env, "cannot register Node connection cleanup");
        }
    } catch (...) {
        (void)napi_delete_async_work(env, bridge->work);
        throw;
    }
    state->bridge_ = bridge.release();
    return state;
}

NodeConnectionState::~NodeConnectionState() {
    // Reference deletion is a basic-env operation and remains required when JavaScript is
    // forbidden.
    if (promise_factory_ != nullptr) {
        (void)napi_delete_reference(env_, promise_factory_);
    }
}

void NodeConnectionState::close() noexcept {
    if (closed_) {
        return;
    }
    closed_ = true;
    connection->close();
    for (auto &observer : streams_) {
        if (auto stream = observer.lock()) {
            stream->close();
        }
    }
    streams_.clear();
    scheduler->close();
    if (bridge_ != nullptr && !bridge_->queued) {
        bridge_->queued = true;
        if (napi_queue_async_work(env_, bridge_->work) != napi_ok) {
            napi_fatal_error("NodeConnectionState::close", NAPI_AUTO_LENGTH,
                             "cannot queue the precreated native drain", NAPI_AUTO_LENGTH);
        }
    }
}

Napi::Promise NodeConnectionState::close_async(Napi::Env env) {
    if (!close_promise_) {
        close_promise_ = create_promise();
    }
    close();
    if (drained_) {
        resolve_close(env);
    }
    return close_promise_->promise();
}

std::unique_ptr<NodePromise> NodeConnectionState::create_promise() const {
    napi_value factory = nullptr;
    if (napi_get_reference_value(env_, promise_factory_, &factory) != napi_ok) {
        throw Napi::Error::New(env_, "cannot read retained Node promise factory");
    }
    return std::make_unique<NodePromise>(Napi::Env(env_), Napi::Function(env_, factory));
}

void NodeConnectionState::observe_stream(const std::shared_ptr<SessionEventStream> &stream) {
    if (closed_) {
        stream->close();
        return;
    }
    std::erase_if(streams_, /** @brief Discard observers whose JavaScript ownership has ended. */
                  [](const auto &observer) { return observer.expired(); });
    streams_.push_back(stream);
}

bool NodeConnectionState::environment_closing() const noexcept {
    if (environment_closing_) {
        return true;
    }
    // Cleanup can pump pending work before hooks run; prototype lookup skips Proxy handlers.
    napi_value global = nullptr;
    napi_value prototype = nullptr;
    return napi_get_global(env_, &global) != napi_ok ||
           napi_get_prototype(env_, global, &prototype) == napi_cannot_run_js;
}

void NodeConnectionState::execute_drain(napi_env, void *data) noexcept {
    static_cast<DrainBridge *>(data)->state->scheduler->drain();
}

void NodeConnectionState::complete_drain(napi_env env, napi_status status, void *data) noexcept {
    auto bridge = std::unique_ptr<DrainBridge>(static_cast<DrainBridge *>(data));
    auto state = bridge->state;
    if (status != napi_ok) {
        napi_fatal_error("NodeConnectionState::complete_drain", NAPI_AUTO_LENGTH,
                         "native connection drain was cancelled", NAPI_AUTO_LENGTH);
    }
    state->drained_ = true;
    state->bridge_ = nullptr;
    state->resolve_close(env);
    if (napi_delete_async_work(env, bridge->work) != napi_ok) {
        napi_fatal_error("NodeConnectionState::complete_drain", NAPI_AUTO_LENGTH,
                         "cannot release native connection drain", NAPI_AUTO_LENGTH);
    }
    bridge->work = nullptr;
    if (napi_remove_async_cleanup_hook(bridge->cleanup) != napi_ok) {
        napi_fatal_error("NodeConnectionState::complete_drain", NAPI_AUTO_LENGTH,
                         "cannot finish native connection cleanup", NAPI_AUTO_LENGTH);
    }
    bridge->cleanup = nullptr;
}

void NodeConnectionState::cleanup_environment(napi_async_cleanup_hook_handle, void *data) noexcept {
    auto &state = *static_cast<DrainBridge *>(data)->state;
    state.environment_closing_ = true;
    state.close();
}

void NodeConnectionState::resolve_close(napi_env env) noexcept {
    if (!close_promise_ || close_promise_resolved_ || environment_closing()) {
        return;
    }
    napi_value undefined = nullptr;
    if (napi_get_undefined(env, &undefined) != napi_ok) {
        napi_fatal_error("NodeConnectionState::resolve_close", NAPI_AUTO_LENGTH,
                         "cannot settle native connection drainage", NAPI_AUTO_LENGTH);
    }
    const auto settled = close_promise_->resolve(Napi::Value(env, undefined));
    if (settled == napi_cannot_run_js) {
        environment_closing_ = true;
        return;
    }
    if (settled != napi_ok) {
        napi_fatal_error("NodeConnectionState::resolve_close", NAPI_AUTO_LENGTH,
                         "cannot settle native connection drainage", NAPI_AUTO_LENGTH);
    }
    close_promise_resolved_ = true;
}
} // namespace tmux_cxx::node_binding
