#pragma once

#include "node_promise.hpp"
#include "node_request_scheduler.hpp"

#include <tmux_cxx/connection/server_connection.hpp>

#include <napi.h>

#include <memory>
#include <string>
#include <vector>

/** @brief Keep Node request and cleanup ownership within the language binding. */
namespace tmux_cxx::node_binding {
/** @brief Own one connection's native requests, observers, and asynchronous cleanup bridge. */
class NodeConnectionState {
  public:
    /** @brief Prepare native ownership and one cleanup work item without admitting requests. */
    static std::shared_ptr<NodeConnectionState> create(Napi::Env env, std::string socket,
                                                       NodeRequestLimits limits,
                                                       const Napi::Function &promise_factory);
    /** @brief Release cached JavaScript ownership after the native cleanup bridge has drained. */
    ~NodeConnectionState();
    /** @brief Prevent duplicating the connection's cleanup registration. */
    NodeConnectionState(const NodeConnectionState &) = delete;
    /** @brief Prevent replacing the connection's cleanup registration. */
    NodeConnectionState &operator=(const NodeConnectionState &) = delete;

    /** @brief Cancel owned native requests and queue drainage without joining JavaScript's thread.
     */
    void close() noexcept;
    /** @brief Share one promise that resolves after native workers and deliveries have drained. */
    Napi::Promise close_async(Napi::Env env);
    /** @brief Create request promise ownership using this connection's retained JavaScript factory.
     */
    std::unique_ptr<NodePromise> create_promise() const;
    /** @brief Retain a weak closure route for this connection's independently owned observer. */
    void observe_stream(const std::shared_ptr<SessionEventStream> &stream);
    /** @brief Detect forbidden JavaScript execution through a read-only Node-API preamble. */
    bool environment_closing() const noexcept;

    const std::shared_ptr<ServerConnection>
        connection; ///< Shared native facade, without server ownership.
    const std::shared_ptr<NodeRequestScheduler>
        scheduler; ///< Bounded native lanes and retirement barrier.

  private:
    struct DrainBridge;
    /** @brief Construct native ownership before registering environment-bound cleanup resources. */
    NodeConnectionState(Napi::Env env, std::string socket, NodeRequestLimits limits,
                        const Napi::Function &promise_factory);
    /** @brief Join native workers and await retirement only on the cleanup work thread. */
    static void execute_drain(napi_env env, void *data) noexcept;
    /** @brief Finish drainage and release cleanup registration on the environment thread. */
    static void complete_drain(napi_env env, napi_status status, void *data) noexcept;
    /** @brief Cancel native work and queue the precreated bridge when the environment exits. */
    static void cleanup_environment(napi_async_cleanup_hook_handle handle, void *data) noexcept;
    /** @brief Resolve the cached close promise while JavaScript execution remains available. */
    void resolve_close(napi_env env) noexcept;

    napi_env env_;                       ///< Environment used only by its owning JavaScript thread.
    DrainBridge *bridge_ = nullptr;      ///< Nonowning link to the bridge retaining this state.
    napi_ref promise_factory_ = nullptr; ///< Controlled factory retained on the environment thread.
    std::unique_ptr<NodePromise> close_promise_; ///< Cached close promise and settlement ownership.
    std::vector<std::weak_ptr<SessionEventStream>> streams_; ///< Owned observer closure routes.
    bool closed_ = false;                 ///< Native admission and observer ownership have closed.
    bool drained_ = false;                ///< Native threads and request deliveries have retired.
    bool close_promise_resolved_ = false; ///< The cached close promise has already been settled.
    bool environment_closing_ =
        false; ///< JavaScript callback execution is unavailable during teardown.
};
} // namespace tmux_cxx::node_binding
