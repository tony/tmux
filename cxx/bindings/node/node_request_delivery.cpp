#include "node_request_delivery.hpp"

#include <chrono>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace tmux_cxx::node_binding {
namespace {
/** @brief Retain only C++ request state across native worker execution and environment loss. */
struct NativeNodeRequest {
    std::shared_ptr<ServerConnection> connection;    ///< Shared native negotiation and ownership.
    std::shared_ptr<NodeRequestScheduler> scheduler; ///< Admission retained until delivery.
    std::shared_ptr<NativeRequestScope> scope;       ///< One admission-time native control scope.
    std::string identity;             ///< Canonical operation supplied by typed registration.
    NodeRequestExecution execute;     ///< Native invocation without JavaScript handles.
    std::optional<TmuxError> failure; ///< Finalized recoverable request failure.
};

/** @brief Own JavaScript references separately from worker-owned C++ request state. */
struct NodeRequestDelivery {
    /** @brief Release environment references on their owning thread, including failed admission. */
    ~NodeRequestDelivery();

    napi_env env; ///< Environment used only by main-thread reference cleanup.
    std::unique_ptr<NodePromise> promise; ///< Resolvers released even when JavaScript is forbidden.
    std::shared_ptr<NodeConnectionState> owner; ///< Main-thread connection cleanup lifetime.
    std::shared_ptr<NativeNodeRequest> request; ///< Result retained through settlement.
    NodeRequestMaterialization materialize;     ///< Typed native-to-JavaScript boundary.
    std::move_only_function<void()> on_settled; ///< Main-thread stream admission cleanup.
    napi_ref receiver = nullptr; ///< JavaScript wrapper retained through promise settlement.
    napi_ref abort_disposable = nullptr; ///< Listener disposed after live delivery.
    napi_ref async_resource = nullptr;   ///< Resource retained for the captured async context.
    napi_async_context async_context = nullptr; ///< Per-request context restored at settlement.
};

/** @brief Translate a failed Node-API setup step before native work can be admitted. */
void checked_status(Napi::Env env, napi_status status) {
    if (status != napi_ok) {
        throw Napi::Error::New(env, "Node request setup failed");
    }
}

/** @brief Accept completed promise settlement or teardown abandonment without hiding unexpected
 * resolver failures. */
void check_promise_settlement(napi_status status) noexcept {
    if (status != napi_ok && status != napi_cannot_run_js) {
        napi_fatal_error("NodePromise::settle", NAPI_AUTO_LENGTH,
                         "controlled Node promise resolver failed", NAPI_AUTO_LENGTH);
    }
}

/** @brief Name conservative effect observations without extending native wire errors. */
std::string_view effects_name(NativeRequestEffects effects) noexcept {
    switch (effects) {
    case NativeRequestEffects::none:
        return "none";
    case NativeRequestEffects::possible:
        return "possible";
    case NativeRequestEffects::reported_success:
        return "reported_success";
    }
    return "possible";
}

/** @brief Materialize finalized native context and effects on one rejected promise. */
Napi::Object request_error(Napi::Env env, const NativeNodeRequest &request,
                           const TmuxError &failure) {
    auto error = Napi::Error::New(env, failure.message).Value();
    error.Set("name", "TmuxError");
    error.Set("code", std::string(tmux_error_code_name(failure.code)));
    error.Set("operation", request.identity);
    error.Set("serverInstance", failure.server_instance.empty()
                                    ? request.connection->observed_server_instance()
                                    : failure.server_instance);
    error.Set("effects", std::string(effects_name(request.scope->effects())));
    return error;
}

/** @brief Release live listener and async-context references only on the JavaScript thread. */
void release_delivery_references(Napi::Env env, NodeRequestDelivery &delivery) {
    if (delivery.abort_disposable != nullptr) {
        napi_value disposable;
        if (!delivery.owner->environment_closing() &&
            napi_get_reference_value(env, delivery.abort_disposable, &disposable) == napi_ok) {
            try {
                auto dispose =
                    Napi::Object(env, disposable)
                        .Get(env.Global().Get("Symbol").As<Napi::Object>().Get("dispose"))
                        .As<Napi::Function>();
                dispose.Call(Napi::Object(env, disposable), {});
            } catch (...) {
                // JavaScript disposal failure cannot prevent native reference cleanup.
            }
        }
        napi_delete_reference(env, delivery.abort_disposable);
        delivery.abort_disposable = nullptr;
    }
    if (delivery.async_context != nullptr) {
        napi_async_destroy(env, delivery.async_context);
        delivery.async_context = nullptr;
    }
    if (delivery.receiver != nullptr) {
        napi_delete_reference(env, delivery.receiver);
        delivery.receiver = nullptr;
    }
    if (delivery.async_resource != nullptr) {
        napi_delete_reference(env, delivery.async_resource);
        delivery.async_resource = nullptr;
    }
}

NodeRequestDelivery::~NodeRequestDelivery() {
    if (env != nullptr) {
        try {
            release_delivery_references(env, *this);
        } catch (...) {
            // Finalization cannot propagate JavaScript or C++ exceptions.
        }
    }
}

/** @brief Delete main-thread delivery state without releasing worker-owned native state early. */
void finalize_delivery(napi_env env, void *data, void *) noexcept {
    std::unique_ptr<NodeRequestDelivery> delivery(static_cast<NodeRequestDelivery *>(data));
    if (env == nullptr) {
        delivery->env = nullptr;
    }
}

/** @brief Settle one completed request or discard it safely after JavaScript execution ends. */
void deliver_request(napi_env env, napi_value, void *context, void *data) noexcept {
    auto *request = static_cast<NativeNodeRequest *>(data);
    auto *delivery = static_cast<NodeRequestDelivery *>(context);
    if (env != nullptr && !delivery->owner->environment_closing()) {
        try {
            Napi::HandleScope handles(env);
            Napi::CallbackScope captured(env, delivery->async_context);
            if (request->scope->stop_token().stop_requested()) {
                request->failure =
                    TmuxError{TmuxErrorCode::cancelled, "Node request was cancelled"};
            }
            if (request->failure) {
                check_promise_settlement(
                    delivery->promise->reject(request_error(env, *request, *request->failure)));
            } else {
                check_promise_settlement(delivery->promise->resolve(delivery->materialize(env)));
            }
        } catch (const Napi::Error &error) {
            check_promise_settlement(delivery->promise->reject(error.Value()));
        } catch (const std::exception &error) {
            check_promise_settlement(
                delivery->promise->reject(Napi::Error::New(env, error.what()).Value()));
        } catch (...) {
            check_promise_settlement(delivery->promise->reject(
                Napi::Error::New(env, "Node request delivery failed").Value()));
        }
    }
    if (delivery->on_settled) {
        delivery->on_settled();
    }
    delivery->materialize = {};
    request->execute = {};
    request->scheduler->retire(request->scope);
}

/** @brief Execute native work and transfer completion ownership exactly once to Node. */
void execute_request(const std::shared_ptr<NativeNodeRequest> &request,
                     napi_threadsafe_function delivery) noexcept {
    try {
        if (request->scope->stop_token().stop_requested()) {
            request->failure = TmuxError{TmuxErrorCode::cancelled, "Node request was cancelled"};
        } else if (std::chrono::steady_clock::now() >= request->scope->deadline()) {
            request->failure =
                TmuxError{TmuxErrorCode::timeout, "Node request expired in its queue"};
        } else {
            request->failure = request->execute(request->scope);
        }
    } catch (const std::exception &error) {
        request->failure = TmuxError{TmuxErrorCode::io, error.what()};
    } catch (...) {
        request->failure = TmuxError{TmuxErrorCode::io, "native Node request failed"};
    }
    const auto status =
        napi_call_threadsafe_function(delivery, request.get(), napi_tsfn_nonblocking);
    if (status != napi_ok) {
        request->scheduler->retire(request->scope);
    }
    if (status != napi_closing) {
        napi_release_threadsafe_function(delivery, napi_tsfn_release);
    }
}

/** @brief Validate request-local bounds and cancellation before any native admission. */
std::pair<std::uint32_t, Napi::Value> request_options(Napi::Env env, Napi::Value options,
                                                      std::uint32_t default_timeout) {
    auto timeout = default_timeout;
    Napi::Value signal = env.Undefined();
    if (!options.IsUndefined()) {
        if (!options.IsObject() || options.IsNull()) {
            throw Napi::TypeError::New(env, "request options must be an object");
        }
        auto object = options.As<Napi::Object>();
        auto value = object.Get("timeoutMs");
        if (!value.IsUndefined()) {
            if (!value.IsNumber()) {
                throw Napi::RangeError::New(env, "timeoutMs must be an integer from 1 through 900");
            }
            const auto number = value.As<Napi::Number>().DoubleValue();
            if (number < 1 || number > 900 || std::floor(number) != number) {
                throw Napi::RangeError::New(env, "timeoutMs must be an integer from 1 through 900");
            }
            timeout = static_cast<std::uint32_t>(number);
        }
        signal = object.Get("signal");
        if (!signal.IsUndefined() &&
            (!signal.IsObject() || !signal.As<Napi::Object>().InstanceOf(
                                       env.Global().Get("AbortSignal").As<Napi::Function>()))) {
            throw Napi::TypeError::New(env, "signal must be an AbortSignal");
        }
    }
    return {timeout, signal};
}
} // namespace

NodeRequestSubmission queue_node_request(Napi::Env env, std::shared_ptr<NodeConnectionState> owner,
                                         Napi::Object receiver, std::string_view identity,
                                         bool may_wait, Napi::Value options,
                                         const Napi::Function &add_abort_listener,
                                         NodeRequestExecution execute,
                                         NodeRequestMaterialization materialize,
                                         std::move_only_function<void()> on_settled) {
    const auto [timeout, signal] =
        request_options(env, options, owner->scheduler->limits().timeout_ms);
    auto request = std::make_shared<NativeNodeRequest>(
        owner->connection, owner->scheduler, std::make_shared<NativeRequestScope>(timeout),
        std::string(identity), std::move(execute), std::nullopt);
    auto delivery =
        std::make_unique<NodeRequestDelivery>(env, owner->create_promise(), owner, request,
                                              std::move(materialize), std::move(on_settled));
    auto promise = delivery->promise->promise();
    if (!signal.IsUndefined() && signal.As<Napi::Object>().Get("aborted").As<Napi::Boolean>()) {
        request->scope->cancel();
        check_promise_settlement(delivery->promise->reject(request_error(
            env, *request, {TmuxErrorCode::cancelled, "Node request was already aborted"})));
        if (delivery->on_settled) {
            delivery->on_settled();
        }
        return {promise, request->scope};
    }
    if (!signal.IsUndefined()) {
        auto cancel = Napi::Function::New(
            env, /** @brief Cancel this native scope without changing sibling admission. */
            [scope = request->scope, scheduler = request->scheduler](const Napi::CallbackInfo &) {
                scheduler->cancel(scope);
            });
        auto disposable = add_abort_listener.Call({signal, cancel});
        checked_status(env, napi_create_reference(env, disposable, 1, &delivery->abort_disposable));
    }
    checked_status(env, napi_create_reference(env, receiver, 1, &delivery->receiver));
    auto resource = Napi::Object::New(env);
    auto name = Napi::String::New(env, std::string(identity));
    checked_status(env, napi_create_reference(env, resource, 1, &delivery->async_resource));
    checked_status(env, napi_async_init(env, resource, name, &delivery->async_context));
    napi_threadsafe_function dispatch;
    checked_status(env, napi_create_threadsafe_function(
                            env, nullptr, resource, name, 1, 1, delivery.get(), finalize_delivery,
                            delivery.get(), deliver_request, &dispatch));
    Result<void> admitted;
    try {
        admitted = request->scheduler->submit(
            request->scope,
            may_wait, /** @brief Execute an admitted scope on its dedicated native lane. */
            [request, dispatch] { execute_request(request, dispatch); });
    } catch (const std::exception &error) {
        admitted = std::unexpected(TmuxError{TmuxErrorCode::io, error.what()});
        owner->close();
    }
    if (!admitted) {
        request->failure = admitted.error();
        check_promise_settlement(
            delivery->promise->reject(request_error(env, *request, *request->failure)));
        if (delivery->on_settled) {
            delivery->on_settled();
        }
        napi_release_threadsafe_function(dispatch, napi_tsfn_release);
    }
    delivery.release();
    return {promise, request->scope};
}
} // namespace tmux_cxx::node_binding
