#pragma once

#include <napi.h>

namespace tmux_cxx::node_binding {
/** @brief Retain a JavaScript promise and settlement functions without an opaque native deferred.
 */
class NodePromise {
  public:
    /** @brief Create and retain the controlled factory's promise, resolve function, and reject
     * function. */
    NodePromise(Napi::Env env, const Napi::Function &factory) : env_(env) {
        const auto result = factory.Call({});
        if (!result.IsObject()) {
            throw Napi::TypeError::New(env, "promise factory must return an object");
        }
        const auto record = result.As<Napi::Object>();
        const auto promise = record.Get("promise");
        const auto resolve = record.Get("resolve");
        const auto reject = record.Get("reject");
        if (!promise.IsPromise() || !resolve.IsFunction() || !reject.IsFunction()) {
            throw Napi::TypeError::New(env,
                                       "promise factory must return promise, resolve, and reject");
        }
        try {
            retain(promise, promise_);
            retain(resolve, resolve_);
            retain(reject, reject_);
        } catch (...) {
            reset_references();
            throw;
        }
    }
    /** @brief Release retained values on the environment thread even when JavaScript execution is
     * forbidden. */
    ~NodePromise() { reset_references(); }
    /** @brief Prevent duplicating ownership of environment-bound references. */
    NodePromise(const NodePromise &) = delete;
    /** @brief Prevent replacing ownership of environment-bound references. */
    NodePromise &operator=(const NodePromise &) = delete;
    /** @brief Keep environment-bound reference ownership at its original address. */
    NodePromise(NodePromise &&) = delete;
    /** @brief Prevent transferring environment-bound reference ownership. */
    NodePromise &operator=(NodePromise &&) = delete;

    /** @brief Return the same retained JavaScript promise on its environment thread. */
    Napi::Promise promise() const {
        napi_value value = nullptr;
        if (napi_get_reference_value(env_, promise_, &value) != napi_ok) {
            throw Napi::Error::New(env_, "cannot read retained Node promise");
        }
        return Napi::Promise(env_, value);
    }
    /** @brief Resolve the promise on the environment thread and return the Node-API settlement
     * status. */
    napi_status resolve(Napi::Value value) noexcept { return settle(resolve_, value); }
    /** @brief Reject the promise on the environment thread and return the Node-API settlement
     * status. */
    napi_status reject(Napi::Value value) noexcept { return settle(reject_, value); }

  private:
    /** @brief Retain one factory value before publishing the complete promise owner. */
    void retain(napi_value value, napi_ref &reference) {
        if (napi_create_reference(env_, value, 1, &reference) != napi_ok) {
            throw Napi::Error::New(env_, "cannot retain Node promise ownership");
        }
    }
    /** @brief Release all partial or complete ownership using basic-environment operations. */
    void reset_references() noexcept {
        for (auto *reference : {&promise_, &resolve_, &reject_}) {
            if (*reference != nullptr) {
                (void)napi_delete_reference(env_, *reference);
                *reference = nullptr;
            }
        }
    }
    /** @brief Call a retained settlement function without constructing exceptions during
     * environment teardown. */
    napi_status settle(napi_ref function, napi_value value) noexcept {
        napi_value callback = nullptr;
        if (const auto status = napi_get_reference_value(env_, function, &callback);
            status != napi_ok) {
            return status;
        }
        napi_value receiver = nullptr;
        if (const auto status = napi_get_undefined(env_, &receiver); status != napi_ok) {
            return status;
        }
        return napi_call_function(env_, receiver, callback, 1, &value, nullptr);
    }

    napi_env env_;               ///< Environment whose thread owns all reference access.
    napi_ref promise_ = nullptr; ///< Stable promise identity until native ownership retires.
    napi_ref resolve_ = nullptr; ///< JavaScript resolver invoked only while execution is available.
    napi_ref reject_ = nullptr;  ///< JavaScript rejector invoked only while execution is available.
};
} // namespace tmux_cxx::node_binding
