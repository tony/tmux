#include "hook_diagnostics.hpp"
#include "node_operation_contracts.hpp"
#include "node_request_delivery.hpp"
#include <tmux_cxx/connection/server_connection.hpp>
#include <tmux_cxx/window/layout_preset.hpp>

#include <napi.h>

#ifndef NODE_ADDON_API_CPP_EXCEPTIONS_ALL
#error "Node callback boundaries must translate all C++ exceptions"
#endif

#include <cmath>
#include <concepts>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace {
using tmux_cxx::node_binding::NodeConnectionState;
using tmux_cxx::node_binding::NodeRequestLimits;
using tmux_cxx::node_binding::queue_node_request;
/** @brief Retain one native session stream and its JavaScript-thread admission state. */
struct NodeSessionStreamState {
    /** @brief Adopt a native stream without copying its observer-owned cursor. */
    explicit NodeSessionStreamState(std::shared_ptr<tmux_cxx::SessionEventStream> stream_value,
                                    std::shared_ptr<NodeConnectionState> owner_value)
        : stream(std::move(stream_value)), owner(std::move(owner_value)) {}

    std::shared_ptr<tmux_cxx::SessionEventStream> stream; ///< Native cursor and cancellation owner.
    std::shared_ptr<NodeConnectionState> owner;           ///< Connection-owned bounded scheduling.
    std::shared_ptr<tmux_cxx::NativeRequestScope> pending_scope; ///< One admitted observer read.
    bool next_pending = false; ///< JavaScript-thread guard against overlapping reads.
};

/** @brief Own environment-local constructors and close live streams during addon teardown. */
struct NodeAddonState {
    /** @brief Cancel streams before releasing references tied to the JavaScript environment. */
    ~NodeAddonState() {
        for (auto &stream : session_streams) {
            if (auto retained = stream.lock()) {
                retained->stream->close();
            }
        }
    }

    /** @brief Retain a weak cleanup route without extending a stream's JavaScript lifetime. */
    void observe(const std::shared_ptr<NodeSessionStreamState> &stream) {
        std::erase_if(session_streams,
                      /** @brief Discard cleanup routes whose JavaScript wrappers are gone. */
                      [](const auto &candidate) { return candidate.expired(); });
        session_streams.emplace_back(stream);
    }

    Napi::FunctionReference add_abort_listener; ///< Disposable Node cancellation registration.
    Napi::FunctionReference promise_factory;    ///< Resolvers with explicit teardown ownership.
    Napi::FunctionReference session_stream_constructor; ///< Environment-local native wrapper.
    std::vector<std::weak_ptr<NodeSessionStreamState>>
        session_streams; ///< Cleanup routes for live native subscriptions.
};

/** @brief Wrap one native session stream in its environment-local JavaScript object. */
Napi::Object
session_event_stream_object(Napi::Env env,
                            const std::shared_ptr<tmux_cxx::SessionEventStream> &stream,
                            const std::shared_ptr<NodeConnectionState> &owner);

/** @brief Closed set of materialized native results awaiting JavaScript translation. */
using NodeOperationValue = std::variant<
    std::monostate, tmux_cxx::SessionSnapshot, std::vector<tmux_cxx::SessionSnapshot>,
    tmux_cxx::SessionWindowSelectionSnapshot, tmux_cxx::SessionObservation,
    tmux_cxx::ClientSnapshot, std::vector<tmux_cxx::ClientSnapshot>,
    tmux_cxx::StockConnectionCompatibility, tmux_cxx::WindowSnapshot, tmux_cxx::WindowLinkSnapshot,
    std::vector<tmux_cxx::WindowLinkSnapshot>, tmux_cxx::PaneSnapshot,
    std::vector<tmux_cxx::PaneSnapshot>, tmux_cxx::PaneTextSnapshot, tmux_cxx::SessionEventBatch,
    std::optional<tmux_cxx::PasteBufferSnapshot>, std::vector<tmux_cxx::PasteBufferSnapshot>,
    tmux_cxx::WindowOptionsSnapshot, tmux_cxx::WindowZoomSnapshot, tmux_cxx::WindowLayoutSnapshot,
    tmux_cxx::PaneStatusSnapshot, tmux_cxx::CopyModeSnapshot,
    tmux_cxx::StartupConfigurationSnapshot, std::shared_ptr<tmux_cxx::SessionEventStream>,
    tmux_cxx::HookTableSnapshot, tmux_cxx::HookDiagnosticsSnapshot, tmux_cxx::KeyTablesSnapshot,
    std::uint32_t, bool, std::string>;

/** @brief Copy a hook owner as a discriminated value with exact bigint entity identities. */
Napi::Object hook_owner_object(Napi::Env env, tmux_cxx::HookOwner owner) {
    auto object = Napi::Object::New(env);
    std::visit(
        /** @brief Preserve the closed owner alternative without resolving its lifetime. */
        [&](auto value) {
            using Owner = decltype(value);
            if constexpr (std::same_as<Owner, tmux_cxx::GlobalSessionHooks>) {
                object.Set("kind", "global_session");
            } else if constexpr (std::same_as<Owner, tmux_cxx::GlobalWindowHooks>) {
                object.Set("kind", "global_window");
            } else if constexpr (std::same_as<Owner, tmux_cxx::SessionHooks>) {
                object.Set("kind", "session");
                object.Set("session", Napi::BigInt::New(env, value.session.value));
            } else if constexpr (std::same_as<Owner, tmux_cxx::WindowHooks>) {
                object.Set("kind", "window");
                object.Set("window", Napi::BigInt::New(env, value.window.value));
            } else {
                object.Set("kind", "pane");
                object.Set("pane", Napi::BigInt::New(env, value.pane.value));
            }
        },
        owner);
    return object;
}

/** @brief Copy one command definition without interpreting its argument bytes as UTF-8. */
Napi::Object command_snapshot_object(Napi::Env env, const tmux_cxx::CommandSnapshot &command) {
    auto object = Napi::Object::New(env);
    object.Set("name", command.name);
    auto arguments = Napi::Array::New(env, command.arguments.size());
    for (std::size_t index = 0; index < command.arguments.size(); ++index) {
        const auto &argument = command.arguments[index];
        arguments.Set(static_cast<std::uint32_t>(index),
                      Napi::Buffer<char>::Copy(env, argument.data(), argument.size()));
    }
    object.Set("arguments", arguments);
    return object;
}

/** @brief Copy one normalized key, optional note, and byte-preserving command body. */
Napi::Object key_binding_object(Napi::Env env, const tmux_cxx::KeyBindingSnapshot &binding) {
    auto object = Napi::Object::New(env);
    object.Set("key", binding.key);
    object.Set("note", env.Null());
    if (binding.note)
        object.Set("note", *binding.note);
    auto commands = Napi::Array::New(env, binding.commands.size());
    for (std::size_t index = 0; index < binding.commands.size(); ++index)
        commands.Set(static_cast<std::uint32_t>(index),
                     command_snapshot_object(env, binding.commands[index]));
    object.Set("commands", commands);
    return object;
}

/** @brief Copy currently named tables independently of server and client-retained lifetimes. */
Napi::Object key_tables_object(Napi::Env env, const tmux_cxx::KeyTablesSnapshot &snapshot) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", snapshot.server_instance);
    auto tables = Napi::Array::New(env, snapshot.tables.size());
    for (std::size_t index = 0; index < snapshot.tables.size(); ++index) {
        const auto &table = snapshot.tables[index];
        auto value = Napi::Object::New(env);
        value.Set("name", table.name);
        auto bindings = Napi::Array::New(env, table.bindings.size());
        for (std::size_t binding = 0; binding < table.bindings.size(); ++binding)
            bindings.Set(static_cast<std::uint32_t>(binding),
                         key_binding_object(env, table.bindings[binding]));
        value.Set("bindings", bindings);
        tables.Set(static_cast<std::uint32_t>(index), value);
    }
    object.Set("tables", tables);
    return object;
}

/** @brief Copy an occupied hook index and its ordered commands, including an empty body. */
Napi::Object hook_member_object(Napi::Env env, const tmux_cxx::HookMemberSnapshot &member) {
    auto object = Napi::Object::New(env);
    object.Set("index", member.index);
    auto commands = Napi::Array::New(env, member.commands.size());
    for (std::size_t index = 0; index < member.commands.size(); ++index)
        commands.Set(static_cast<std::uint32_t>(index),
                     command_snapshot_object(env, member.commands[index]));
    object.Set("commands", commands);
    return object;
}

/** @brief Copy one declaration while distinguishing inherited assignments from empty local arrays.
 */
Napi::Object hook_snapshot_object(Napi::Env env, const tmux_cxx::HookSnapshot &hook) {
    auto object = Napi::Object::New(env);
    object.Set("name", hook.name);
    switch (hook.scope) {
    case tmux_cxx::HookScope::session:
        object.Set("scope", "session");
        break;
    case tmux_cxx::HookScope::window:
        object.Set("scope", "window");
        break;
    case tmux_cxx::HookScope::pane:
        object.Set("scope", "pane");
        break;
    }
    object.Set("members", env.Null());
    if (hook.members) {
        auto members = Napi::Array::New(env, hook.members->size());
        for (std::size_t index = 0; index < hook.members->size(); ++index)
            members.Set(static_cast<std::uint32_t>(index),
                        hook_member_object(env, hook.members->at(index)));
        object.Set("members", members);
    }
    return object;
}

/** @brief Copy owner-qualified declarations without retaining native state or execution lifetimes.
 */
Napi::Object hook_table_object(Napi::Env env, const tmux_cxx::HookTableSnapshot &snapshot) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", snapshot.server_instance);
    object.Set("owner", hook_owner_object(env, snapshot.owner));
    auto hooks = Napi::Array::New(env, snapshot.hooks.size());
    for (std::size_t index = 0; index < snapshot.hooks.size(); ++index)
        hooks.Set(static_cast<std::uint32_t>(index),
                  hook_snapshot_object(env, snapshot.hooks[index]));
    object.Set("hooks", hooks);
    return object;
}

/** @brief Translate retained startup causes into independently owned JavaScript values. */
Napi::Object startup_configuration_object(Napi::Env env,
                                          const tmux_cxx::StartupConfigurationSnapshot &snapshot) {
    std::string_view phase;
    switch (snapshot.phase) {
    case tmux_cxx::StartupConfigurationPhase::disabled:
        phase = "disabled";
        break;
    case tmux_cxx::StartupConfigurationPhase::configured:
        phase = "configured";
        break;
    case tmux_cxx::StartupConfigurationPhase::running:
        phase = "running";
        break;
    case tmux_cxx::StartupConfigurationPhase::complete:
        phase = "complete";
        break;
    }
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", snapshot.server_instance);
    object.Set("phase", Napi::String::New(env, phase.data(), phase.size()));
    auto causes = Napi::Array::New(env, snapshot.causes.size());
    for (std::size_t index = 0; index < snapshot.causes.size(); ++index)
        causes.Set(static_cast<std::uint32_t>(index), snapshot.causes[index]);
    object.Set("causes", causes);
    object.Set("causesTruncated", snapshot.causes_truncated);
    return object;
}

/** @brief Materialize snapshot identities as exact bigint values on the JavaScript thread. */
Napi::Object session_object(Napi::Env env, const tmux_cxx::SessionSnapshot &session) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, session.id.value));
    object.Set("window", Napi::BigInt::New(env, session.window.value));
    object.Set("link", Napi::BigInt::New(env, session.link.value));
    object.Set("pane", Napi::BigInt::New(env, session.pane.value));
    object.Set("name", Napi::String::New(env, session.name));
    object.Set("revision", Napi::BigInt::New(env, session.revision));
    return object;
}
/** @brief Materialize session-owned current and previous window memberships as exact identities. */
Napi::Object
session_window_selection_object(Napi::Env env,
                                const tmux_cxx::SessionWindowSelectionSnapshot &selection) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", Napi::String::New(env, selection.server_instance));
    object.Set("session", Napi::BigInt::New(env, selection.session.value));
    object.Set("currentLink", Napi::BigInt::New(env, selection.current_link.value));
    if (selection.previous_link) {
        object.Set("previousLink", Napi::BigInt::New(env, selection.previous_link->value));
    } else {
        object.Set("previousLink", env.Null());
    }
    object.Set("revision", Napi::BigInt::New(env, selection.revision));
    return object;
}
/** @brief Materialize an owner-qualified session event position as exact JavaScript values. */
Napi::Object session_event_cursor_object(Napi::Env env,
                                         const tmux_cxx::SessionEventCursor &cursor) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", cursor.server_instance);
    object.Set("nextSequence", Napi::BigInt::New(env, cursor.next_sequence));
    return object;
}
/** @brief Materialize a session catalog and its following event position on the JavaScript thread.
 */
Napi::Object session_observation_object(Napi::Env env,
                                        const tmux_cxx::SessionObservation &observation) {
    auto object = Napi::Object::New(env);
    auto sessions = Napi::Array::New(env, observation.sessions.size());
    for (std::size_t index = 0; index < observation.sessions.size(); ++index) {
        sessions.Set(static_cast<std::uint32_t>(index),
                     session_object(env, observation.sessions[index]));
    }
    object.Set("sessions", sessions);
    object.Set("nextEvent", session_event_cursor_object(env, observation.next_event));
    return object;
}
/** @brief Materialize one typed committed session event with a stable discriminator. */
Napi::Object session_event_object(Napi::Env env, const tmux_cxx::SessionEvent &session_event) {
    return std::visit(
        /** @brief Materialize the active typed event alternative with its stable discriminator. */
        [env](const auto &event) {
            using Event = std::remove_cvref_t<decltype(event)>;
            auto object = Napi::Object::New(env);
            if constexpr (std::same_as<Event, tmux_cxx::SessionCreatedEvent>) {
                object.Set("kind", "session_created");
                object.Set("session", session_object(env, event.session));
            } else if constexpr (std::same_as<Event, tmux_cxx::SessionRenamedEvent>) {
                object.Set("kind", "session_renamed");
                object.Set("session", Napi::BigInt::New(env, event.session.value));
                object.Set("name", event.name);
                object.Set("revision", Napi::BigInt::New(env, event.revision));
            } else if constexpr (std::same_as<Event, tmux_cxx::SessionClosedEvent>) {
                object.Set("kind", "session_closed");
                object.Set("session", Napi::BigInt::New(env, event.session.value));
                object.Set("name", event.name);
                object.Set("revision", Napi::BigInt::New(env, event.revision));
            }
            return object;
        },
        session_event);
}
/** @brief Materialize one committed session record without adding a stream discriminator. */
Napi::Object session_event_record_object(Napi::Env env,
                                         const tmux_cxx::SessionEventRecord &record) {
    auto object = Napi::Object::New(env);
    object.Set("sequence", Napi::BigInt::New(env, record.sequence));
    object.Set("event", session_event_object(env, record.event));
    return object;
}
/** @brief Materialize ordered committed events and the cursor following their batch. */
Napi::Object session_event_batch_object(Napi::Env env, const tmux_cxx::SessionEventBatch &batch) {
    auto object = Napi::Object::New(env);
    auto records = Napi::Array::New(env, batch.records.size());
    for (std::size_t index = 0; index < batch.records.size(); ++index) {
        records.Set(static_cast<std::uint32_t>(index),
                    session_event_record_object(env, batch.records[index]));
    }
    object.Set("records", records);
    object.Set("nextCursor", session_event_cursor_object(env, batch.next_cursor));
    return object;
}
/** @brief Materialize one stream event, recovery gap, or empty wait on the JavaScript thread. */
Napi::Value
session_event_stream_item_value(Napi::Env env,
                                const std::optional<tmux_cxx::SessionEventStreamItem> &item) {
    if (!item) {
        return env.Null();
    }
    return std::visit(
        /** @brief Add the stable stream discriminator to the active item alternative. */
        [env](const auto &value) -> Napi::Value {
            using Item = std::remove_cvref_t<decltype(value)>;
            if constexpr (std::same_as<Item, tmux_cxx::SessionEventRecord>) {
                auto object = session_event_record_object(env, value);
                object.Set("kind", "event");
                return object;
            } else {
                auto object = Napi::Object::New(env);
                object.Set("kind", "gap");
                object.Set("missedFrom", session_event_cursor_object(env, value.missed_from));
                object.Set("replacement", session_observation_object(env, value.replacement));
                return object;
            }
        },
        *item);
}
/** @brief Materialize copied client attachment state without exposing terminal descriptors. */
Napi::Object client_object(Napi::Env env, const tmux_cxx::ClientSnapshot &client) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, client.id.value));
    if (client.session) {
        object.Set("session", Napi::BigInt::New(env, client.session->value));
    } else {
        object.Set("session", env.Null());
    }
    object.Set("detachedFrom", Napi::String::New(env, client.detached_from));
    object.Set("identified", Napi::Boolean::New(env, client.identified));
    object.Set("hasTerminal", Napi::Boolean::New(env, client.has_terminal));
    object.Set("rows", Napi::Number::New(env, client.rows));
    object.Set("columns", Napi::Number::New(env, client.columns));
    object.Set("revision", Napi::BigInt::New(env, client.revision));
    return object;
}
/** @brief Copy UTF-8 report entries into one JavaScript array on the JavaScript thread. */
Napi::Array text_array(Napi::Env env, const std::vector<std::string> &values) {
    auto array = Napi::Array::New(env, values.size());
    for (std::size_t index = 0; index < values.size(); ++index) {
        array.Set(static_cast<std::uint32_t>(index), Napi::String::New(env, values[index]));
    }
    return array;
}
/** @brief Materialize one stock connection's profile, support, evidence, quirks, and limits. */
Napi::Object
stock_compatibility_object(Napi::Env env,
                           const tmux_cxx::StockConnectionCompatibility &compatibility) {
    namespace stock = tmux_cxx::protocol::tmux;
    auto object = Napi::Object::New(env);
    object.Set("profile", compatibility.profile);
    object.Set("release", compatibility.release);
    object.Set("releaseUncertain", compatibility.release_uncertain);
    object.Set("direction", std::string(stock::protocol_direction_name(compatibility.direction)));
    object.Set("mode", std::string(stock::connection_mode_name(compatibility.mode)));
    object.Set("tier", std::string(stock::support_tier_name(compatibility.tier)));
    object.Set("support", std::string(stock::capability_support_name(compatibility.support)));
    object.Set("verification",
               std::string(stock::compatibility_verification_name(compatibility.verification)));
    object.Set("commands", text_array(env, compatibility.commands));
    object.Set("quirks", text_array(env, compatibility.quirks));
    object.Set("evidence", text_array(env, compatibility.evidence));
    object.Set("limitations", text_array(env, compatibility.limitations));
    return object;
}
/** @brief Materialize a shared window value with exact bigint identities and revision. */
Napi::Object window_object(Napi::Env env, const tmux_cxx::WindowSnapshot &window) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, window.id.value));
    object.Set("pane", Napi::BigInt::New(env, window.pane.value));
    object.Set("name", Napi::String::New(env, window.name));
    object.Set("rows", Napi::Number::New(env, window.rows));
    object.Set("columns", Napi::Number::New(env, window.columns));
    object.Set("revision", Napi::BigInt::New(env, window.revision));
    return object;
}
/** @brief Materialize the owner-qualified zoom target with exact bigint identities and revision. */
Napi::Object window_zoom_object(Napi::Env env, const tmux_cxx::WindowZoomSnapshot &zoom) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", Napi::String::New(env, zoom.server_instance));
    object.Set("window", Napi::BigInt::New(env, zoom.window.value));
    if (zoom.pane) {
        object.Set("pane", Napi::BigInt::New(env, zoom.pane->value));
    } else {
        object.Set("pane", env.Null());
    }
    object.Set("revision", Napi::BigInt::New(env, zoom.revision));
    return object;
}
/** @brief Materialize owner-qualified saved and visible layout strings with exact identities. */
Napi::Object window_layout_object(Napi::Env env, const tmux_cxx::WindowLayoutSnapshot &layout) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", Napi::String::New(env, layout.server_instance));
    object.Set("window", Napi::BigInt::New(env, layout.window.value));
    object.Set("layout", Napi::String::New(env, layout.layout));
    object.Set("visibleLayout", Napi::String::New(env, layout.visible_layout));
    object.Set("revision", Napi::BigInt::New(env, layout.revision));
    return object;
}
/** @brief Materialize membership identities as bigints and the bounded session index as a number.
 */
Napi::Object window_link_object(Napi::Env env, const tmux_cxx::WindowLinkSnapshot &link) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, link.id.value));
    object.Set("session", Napi::BigInt::New(env, link.session.value));
    object.Set("window", Napi::BigInt::New(env, link.window.value));
    object.Set("index", Napi::Number::New(env, link.index));
    object.Set("revision", Napi::BigInt::New(env, link.revision));
    return object;
}
/** @brief Materialize copied buffer metadata with an exact JavaScript revision. */
Napi::Object paste_buffer_object(Napi::Env env, const tmux_cxx::PasteBufferSnapshot &buffer) {
    auto object = Napi::Object::New(env);
    object.Set("name", buffer.name);
    object.Set("byteCount", Napi::Number::New(env, buffer.byte_count));
    object.Set("automatic", Napi::Boolean::New(env, buffer.automatic));
    object.Set("revision", Napi::BigInt::New(env, buffer.revision));
    return object;
}
/** @brief Materialize owner-qualified options with cataloged mode names and exact identities. */
Napi::Object window_options_object(Napi::Env env, const tmux_cxx::WindowOptionsSnapshot &options) {
    const auto mode = std::ranges::find(tmux_cxx::window_mode_keys, options.mode_keys,
                                        &tmux_cxx::WindowModeKeysDescription::mode_keys);
    if (mode == tmux_cxx::window_mode_keys.end()) {
        throw Napi::Error::New(env, "native window options contain an unknown mode-key value");
    }
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", options.server_instance);
    if (options.window) {
        object.Set("window", Napi::BigInt::New(env, options.window->value));
    } else {
        object.Set("window", env.Null());
    }
    object.Set("modeKeys", std::string(mode->name));
    object.Set("revision", Napi::BigInt::New(env, options.revision));
    return object;
}
/** @brief Materialize one pane's window-owned geometry and active selection. */
Napi::Object pane_object(Napi::Env env, const tmux_cxx::PaneSnapshot &pane) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, pane.id.value));
    object.Set("window", Napi::BigInt::New(env, pane.window.value));
    object.Set("top", Napi::Number::New(env, pane.top));
    object.Set("left", Napi::Number::New(env, pane.left));
    object.Set("rows", Napi::Number::New(env, pane.rows));
    object.Set("columns", Napi::Number::New(env, pane.columns));
    object.Set("active", Napi::Boolean::New(env, pane.active));
    object.Set("revision", Napi::BigInt::New(env, pane.revision));
    return object;
}
/** @brief Materialize copied pane text with exact owner identity and terminal freshness on the
 * JavaScript thread. */
Napi::Object pane_text_object(Napi::Env env, const tmux_cxx::PaneTextSnapshot &text) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", Napi::String::New(env, text.server_instance));
    object.Set("pane", Napi::BigInt::New(env, text.pane.value));
    object.Set("revision", Napi::BigInt::New(env, text.revision));
    object.Set("rows", text.rows);
    object.Set("columns", text.columns);
    object.Set("cursorRow", text.cursor_row);
    object.Set("cursorColumn", text.cursor_column);
    object.Set("cursorVisible", text.cursor_visible);
    object.Set("alternateScreen", text.alternate_screen);
    object.Set("complete", text.complete);
    object.Set("historyLines", text.history_lines);
    object.Set("historyGap", text.history_gap);
    object.Set("inputOpen", text.input_open);
    object.Set("inputPending", text.input_pending);
    auto lines = Napi::Array::New(env, text.lines.size());
    for (std::size_t row = 0; row < text.lines.size(); ++row) {
        lines.Set(static_cast<std::uint32_t>(row), Napi::String::New(env, text.lines[row]));
    }
    object.Set("lines", lines);
    return object;
}
/** @brief Materialize retained pane history and completed-program state without narrowing byte
 * counts. */
Napi::Object pane_status_object(Napi::Env env, const tmux_cxx::PaneStatusSnapshot &status) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", Napi::String::New(env, status.server_instance));
    object.Set("pane", Napi::BigInt::New(env, status.pane.value));
    object.Set("historySize", Napi::Number::New(env, status.history_size));
    object.Set("historyLimit", Napi::Number::New(env, status.history_limit));
    object.Set("historyBytes", Napi::BigInt::New(env, status.history_bytes));
    object.Set("dead", Napi::Boolean::New(env, status.dead));
    object.Set("revision", Napi::BigInt::New(env, status.revision));
    return object;
}
/** @brief Materialize absolute frozen-backing coordinates on the JavaScript thread. */
Napi::Object copy_position_object(Napi::Env env, tmux_cxx::CopyPosition position) {
    auto object = Napi::Object::New(env);
    object.Set("row", position.row);
    object.Set("column", position.column);
    return object;
}
/** @brief Expose only the captured source alternative and retain its full revision width. */
Napi::Object copy_mode_source_object(Napi::Env env, const tmux_cxx::CopyModeSource &source) {
    return std::visit(
        /** @brief Copy one concrete source on the JavaScript thread without inventing absent
           fields. */
        [env](const auto &value) {
            using Source = std::remove_cvref_t<decltype(value)>;
            auto object = Napi::Object::New(env);
            object.Set("revision", Napi::BigInt::New(env, value.revision));
            object.Set("complete", value.complete);
            if constexpr (std::same_as<Source, tmux_cxx::ProgramHistorySource>) {
                object.Set("kind", "program_history");
                object.Set("historyLines", value.history_lines);
                object.Set("alternateScreen", value.alternate_screen);
                object.Set("historyGap", value.history_gap);
            } else {
                static_assert(std::same_as<Source, tmux_cxx::CommandOutputSource>);
                object.Set("kind", "command_output");
                object.Set("prefixDiscarded", value.prefix_discarded);
            }
            return object;
        },
        source);
}
/** @brief Materialize copied frozen state with exact owner and display revisions. */
Napi::Object copy_mode_object(Napi::Env env, const tmux_cxx::CopyModeSnapshot &snapshot) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", snapshot.server_instance);
    object.Set("pane", Napi::BigInt::New(env, snapshot.pane.value));
    object.Set("displayRevision", Napi::BigInt::New(env, snapshot.display_revision));
    if (!snapshot.mode) {
        object.Set("mode", env.Null());
        return object;
    }
    const auto &mode = *snapshot.mode;
    const auto keys = std::ranges::find(tmux_cxx::window_mode_keys, mode.mode_keys,
                                        &tmux_cxx::WindowModeKeysDescription::mode_keys);
    const auto highlight = std::ranges::find(tmux_cxx::window_mode_keys, mode.highlight_keys,
                                             &tmux_cxx::WindowModeKeysDescription::mode_keys);
    if (keys == tmux_cxx::window_mode_keys.end() || highlight == tmux_cxx::window_mode_keys.end()) {
        throw Napi::Error::New(env, "native copy mode contains an unknown mode-key value");
    }
    auto state = Napi::Object::New(env);
    state.Set("rows", mode.rows);
    state.Set("columns", mode.columns);
    state.Set("backingLines", mode.backing_lines);
    state.Set("viewportTop", mode.viewport_top);
    state.Set("cursor", copy_position_object(env, mode.cursor));
    if (mode.selection) {
        auto selection = Napi::Object::New(env);
        selection.Set("anchor", copy_position_object(env, mode.selection->anchor));
        selection.Set("end", copy_position_object(env, mode.selection->end));
        state.Set("selection", selection);
    } else {
        state.Set("selection", env.Null());
    }
    state.Set("source", copy_mode_source_object(env, mode.source));
    state.Set("modeKeys", std::string(keys->name));
    state.Set("highlightKeys", std::string(highlight->name));
    auto lines = Napi::Array::New(env, mode.lines.size());
    for (std::size_t row = 0; row < mode.lines.size(); ++row) {
        lines.Set(static_cast<std::uint32_t>(row), Napi::String::New(env, mode.lines[row]));
    }
    state.Set("lines", lines);
    object.Set("mode", state);
    return object;
}
/** @brief Convert completed native values on the JavaScript thread, preserving raw bytes as
 * Buffers. */
Napi::Value to_javascript(Napi::Env env, const NodeOperationValue &operation_value,
                          const std::shared_ptr<NodeConnectionState> &owner) {
    if (auto mode = std::get_if<tmux_cxx::CopyModeSnapshot>(&operation_value)) {
        return copy_mode_object(env, *mode);
    }
    if (auto stream =
            std::get_if<std::shared_ptr<tmux_cxx::SessionEventStream>>(&operation_value)) {
        return session_event_stream_object(env, *stream, owner);
    }
    if (auto batch = std::get_if<tmux_cxx::SessionEventBatch>(&operation_value)) {
        return session_event_batch_object(env, *batch);
    }
    if (auto observation = std::get_if<tmux_cxx::SessionObservation>(&operation_value)) {
        return session_observation_object(env, *observation);
    }
    if (auto startup = std::get_if<tmux_cxx::StartupConfigurationSnapshot>(&operation_value)) {
        return startup_configuration_object(env, *startup);
    }
    if (auto tables = std::get_if<tmux_cxx::KeyTablesSnapshot>(&operation_value))
        return key_tables_object(env, *tables);
    if (auto hooks = std::get_if<tmux_cxx::HookTableSnapshot>(&operation_value))
        return hook_table_object(env, *hooks);
    if (auto diagnostics = std::get_if<tmux_cxx::HookDiagnosticsSnapshot>(&operation_value))
        return tmux_cxx::node_binding::hook_diagnostics_object(env, *diagnostics);
    if (auto index = std::get_if<std::uint32_t>(&operation_value))
        return Napi::Number::New(env, *index);
    if (auto changed = std::get_if<bool>(&operation_value))
        return Napi::Boolean::New(env, *changed);
    if (auto text = std::get_if<tmux_cxx::PaneTextSnapshot>(&operation_value)) {
        return pane_text_object(env, *text);
    }
    if (auto status = std::get_if<tmux_cxx::PaneStatusSnapshot>(&operation_value)) {
        return pane_status_object(env, *status);
    }
    if (auto session = std::get_if<tmux_cxx::SessionSnapshot>(&operation_value)) {
        return session_object(env, *session);
    }
    if (auto selection = std::get_if<tmux_cxx::SessionWindowSelectionSnapshot>(&operation_value)) {
        return session_window_selection_object(env, *selection);
    }
    if (auto sessions = std::get_if<std::vector<tmux_cxx::SessionSnapshot>>(&operation_value)) {
        auto array = Napi::Array::New(env, sessions->size());
        for (std::size_t i = 0; i < sessions->size(); ++i) {
            array.Set(static_cast<std::uint32_t>(i), session_object(env, (*sessions)[i]));
        }
        return array;
    }
    if (auto client = std::get_if<tmux_cxx::ClientSnapshot>(&operation_value)) {
        return client_object(env, *client);
    }
    if (auto clients = std::get_if<std::vector<tmux_cxx::ClientSnapshot>>(&operation_value)) {
        auto array = Napi::Array::New(env, clients->size());
        for (std::size_t index = 0; index < clients->size(); ++index) {
            array.Set(static_cast<std::uint32_t>(index), client_object(env, (*clients)[index]));
        }
        return array;
    }
    if (auto compatibility =
            std::get_if<tmux_cxx::StockConnectionCompatibility>(&operation_value)) {
        return stock_compatibility_object(env, *compatibility);
    }
    if (auto text = std::get_if<std::string>(&operation_value)) {
        return Napi::Buffer<char>::Copy(env, text->data(), text->size());
    }
    if (auto window = std::get_if<tmux_cxx::WindowSnapshot>(&operation_value)) {
        return window_object(env, *window);
    }
    if (auto link = std::get_if<tmux_cxx::WindowLinkSnapshot>(&operation_value)) {
        return window_link_object(env, *link);
    }
    if (auto links = std::get_if<std::vector<tmux_cxx::WindowLinkSnapshot>>(&operation_value)) {
        auto array = Napi::Array::New(env, links->size());
        for (std::size_t i = 0; i < links->size(); ++i) {
            array.Set(static_cast<std::uint32_t>(i), window_link_object(env, (*links)[i]));
        }
        return array;
    }
    if (auto pane = std::get_if<tmux_cxx::PaneSnapshot>(&operation_value)) {
        return pane_object(env, *pane);
    }
    if (auto panes = std::get_if<std::vector<tmux_cxx::PaneSnapshot>>(&operation_value)) {
        auto array = Napi::Array::New(env, panes->size());
        for (std::size_t index = 0; index < panes->size(); ++index) {
            array.Set(static_cast<std::uint32_t>(index), pane_object(env, (*panes)[index]));
        }
        return array;
    }
    if (auto buffer = std::get_if<std::optional<tmux_cxx::PasteBufferSnapshot>>(&operation_value)) {
        if (!*buffer) {
            return env.Null();
        }
        return paste_buffer_object(env, **buffer);
    }
    if (auto buffers = std::get_if<std::vector<tmux_cxx::PasteBufferSnapshot>>(&operation_value)) {
        auto array = Napi::Array::New(env, buffers->size());
        for (std::size_t index = 0; index < buffers->size(); ++index) {
            array.Set(static_cast<std::uint32_t>(index),
                      paste_buffer_object(env, (*buffers)[index]));
        }
        return array;
    }
    if (auto options = std::get_if<tmux_cxx::WindowOptionsSnapshot>(&operation_value)) {
        return window_options_object(env, *options);
    }
    if (auto zoom = std::get_if<tmux_cxx::WindowZoomSnapshot>(&operation_value)) {
        return window_zoom_object(env, *zoom);
    }
    if (auto layout = std::get_if<tmux_cxx::WindowLayoutSnapshot>(&operation_value)) {
        return window_layout_object(env, *layout);
    }
    return env.Undefined();
}
/** @brief Move successful native values without discarding structured failures. */
template <class T> tmux_cxx::Result<NodeOperationValue> to_node_result(tmux_cxx::Result<T> result) {
    if (!result) {
        return std::unexpected(result.error());
    }
    return NodeOperationValue(std::move(*result));
}
/** @brief Move a successful subscription into shared binding lifetime without sharing its cursor.
 */
tmux_cxx::Result<NodeOperationValue>
to_node_result(tmux_cxx::Result<tmux_cxx::SessionEventStream> result) {
    if (!result) {
        return std::unexpected(result.error());
    }
    return NodeOperationValue(std::make_shared<tmux_cxx::SessionEventStream>(std::move(*result)));
}
/** @brief Preserve mutation failures and represent successful completion without a value. */
tmux_cxx::Result<NodeOperationValue> to_node_result(tmux_cxx::Result<void> result) {
    if (!result) {
        return std::unexpected(result.error());
    }
    return NodeOperationValue(std::monostate{});
}

/** @brief Copy required JavaScript text without coercing non-string arguments. */
std::string string_arg(const Napi::CallbackInfo &info, std::size_t index) {
    if (index >= info.Length() || !info[index].IsString()) {
        throw Napi::TypeError::New(info.Env(), "expected a string argument");
    }
    return info[index].As<Napi::String>().Utf8Value();
}
/** @brief Translate an exact unsigned 64-bit bigint before shared C++ identity resolution. */
std::uint64_t id_value(Napi::Value value) {
    if (!value.IsBigInt()) {
        throw Napi::TypeError::New(value.Env(), "identities must be bigint");
    }
    bool lossless = false;
    auto identity = value.As<Napi::BigInt>().Uint64Value(&lossless);
    if (!lossless) {
        throw Napi::RangeError::New(value.Env(), "identity must be an unsigned 64-bit value");
    }
    return identity;
}
/** @brief Validate a required identity argument before scheduling native work. */
std::uint64_t id_arg(const Napi::CallbackInfo &info, std::size_t index) {
    return id_value(info[index]);
}
/** @brief Copy a tagged hook owner before leaving the JavaScript thread. */
tmux_cxx::HookOwner hook_owner_arg(const Napi::CallbackInfo &info, std::size_t index) {
    if (!info[index].IsObject() || info[index].IsNull())
        throw Napi::TypeError::New(info.Env(), "hook owner must be a tagged object");
    const auto object = info[index].As<Napi::Object>();
    const auto kind = object.Get("kind");
    if (!kind.IsString())
        throw Napi::TypeError::New(info.Env(), "hook owner requires a kind");
    const auto name = kind.As<Napi::String>().Utf8Value();
    if (name == "global_session")
        return tmux_cxx::GlobalSessionHooks{};
    if (name == "global_window")
        return tmux_cxx::GlobalWindowHooks{};
    if (name == "session")
        return tmux_cxx::SessionHooks{tmux_cxx::SessionId{id_value(object.Get("session"))}};
    if (name == "window")
        return tmux_cxx::WindowHooks{tmux_cxx::WindowId{id_value(object.Get("window"))}};
    if (name == "pane")
        return tmux_cxx::PaneHooks{tmux_cxx::PaneId{id_value(object.Get("pane"))}};
    throw Napi::TypeError::New(info.Env(), "unknown hook owner kind");
}
/** @brief Translate explicit null to global defaults or validate one shared-window bigint. */
tmux_cxx::WindowOptionTarget window_option_target_arg(const Napi::CallbackInfo &info,
                                                      std::size_t index) {
    if (index < info.Length() && info[index].IsNull()) {
        return tmux_cxx::GlobalWindowOptions{};
    }
    return tmux_cxx::WindowId{id_arg(info, index)};
}
/** @brief Copy and validate one owner-qualified event cursor before admitting worker execution. */
tmux_cxx::SessionEventCursor session_event_cursor_arg(const Napi::CallbackInfo &info,
                                                      std::size_t index) {
    if (index >= info.Length() || !info[index].IsObject()) {
        throw Napi::TypeError::New(info.Env(), "event cursor must be an object");
    }
    const auto object = info[index].As<Napi::Object>();
    const auto server_instance = object.Get("serverInstance");
    const auto next_sequence = object.Get("nextSequence");
    if (!server_instance.IsString() || !next_sequence.IsBigInt()) {
        throw Napi::TypeError::New(info.Env(),
                                   "event cursor requires serverInstance and nextSequence");
    }
    bool lossless = false;
    const auto sequence = next_sequence.As<Napi::BigInt>().Uint64Value(&lossless);
    if (!lossless) {
        throw Napi::RangeError::New(info.Env(), "event cursor sequence exceeds uint64");
    }
    return {server_instance.As<Napi::String>().Utf8Value(), sequence};
}
/** @brief Translate an exact unsigned 32-bit JavaScript integer before operation-specific
 * validation. */
std::uint32_t uint32_arg(const Napi::CallbackInfo &info, std::size_t position) {
    if (position >= info.Length() || !info[position].IsNumber()) {
        throw Napi::TypeError::New(info.Env(), "expected an unsigned 32-bit number");
    }
    const auto number = info[position].As<Napi::Number>().DoubleValue();
    if (!std::isfinite(number) || number < 0 ||
        number > std::numeric_limits<std::uint32_t>::max() || number != std::trunc(number)) {
        throw Napi::RangeError::New(info.Env(), "expected an integer in 0..4294967295");
    }
    return static_cast<std::uint32_t>(number);
}

/** @brief Keep omitted pane dimensions absent and validate present unsigned cell counts before
 * queuing. */
std::optional<std::uint32_t> optional_cell_count_arg(const Napi::CallbackInfo &info,
                                                     std::size_t position) {
    if (position >= info.Length() || info[position].IsUndefined() || info[position].IsNull()) {
        return std::nullopt;
    }
    return uint32_arg(info, position);
}

/** @brief Default omitted flags to false and reject coercion before worker admission. */
bool optional_boolean_arg(const Napi::CallbackInfo &info, std::size_t position) {
    if (position >= info.Length() || info[position].IsUndefined()) {
        return false;
    }
    if (!info[position].IsBoolean()) {
        throw Napi::TypeError::New(info.Env(), "expected a boolean flag");
    }
    return info[position].As<Napi::Boolean>().Value();
}

/** @brief Translate the declared pane split spelling without accepting implicit variants. */
tmux_cxx::PaneSplitOrientation pane_split_orientation_arg(const Napi::CallbackInfo &info,
                                                          std::size_t index) {
    const auto orientation = string_arg(info, index);
    if (orientation == "left_right") {
        return tmux_cxx::PaneSplitOrientation::left_right;
    }
    if (orientation == "top_bottom") {
        return tmux_cxx::PaneSplitOrientation::top_bottom;
    }
    throw Napi::RangeError::New(info.Env(),
                                "pane split orientation must be left_right or top_bottom");
}

/** @brief Translate the four border directions before admitting asynchronous layout mutation. */
tmux_cxx::PaneResizeDirection pane_resize_direction_arg(const Napi::CallbackInfo &info,
                                                        std::size_t index) {
    const auto direction = string_arg(info, index);
    if (direction == "left") {
        return tmux_cxx::PaneResizeDirection::left;
    }
    if (direction == "right") {
        return tmux_cxx::PaneResizeDirection::right;
    }
    if (direction == "up") {
        return tmux_cxx::PaneResizeDirection::up;
    }
    if (direction == "down") {
        return tmux_cxx::PaneResizeDirection::down;
    }
    throw Napi::RangeError::New(info.Env(),
                                "pane resize direction must be left, right, up, or down");
}

/** @brief Resolve an exact tmux layout name through the immutable C++ preset catalog. */
tmux_cxx::WindowLayoutPreset window_layout_preset_arg(const Napi::CallbackInfo &info,
                                                      std::size_t index) {
    const auto name = string_arg(info, index);
    for (const auto &layout : tmux_cxx::window_layout_presets) {
        if (layout.name == name) {
            return layout.preset;
        }
    }
    throw Napi::RangeError::New(info.Env(), "unknown window layout preset");
}
/** @brief Resolve a closed relative copy direction through the immutable C++ catalog. */
tmux_cxx::CopyCursorDirection copy_cursor_direction_arg(const Napi::CallbackInfo &info,
                                                        std::size_t index) {
    const auto name = string_arg(info, index);
    for (const auto &direction : tmux_cxx::copy_cursor_directions) {
        if (direction.name == name) {
            return direction.direction;
        }
    }
    throw Napi::RangeError::New(info.Env(), "unknown copy cursor direction");
}
/** @brief Resolve an uncounted copy destination through the immutable C++ catalog. */
tmux_cxx::CopyCursorDestination copy_cursor_destination_arg(const Napi::CallbackInfo &info,
                                                            std::size_t index) {
    const auto name = string_arg(info, index);
    for (const auto &destination : tmux_cxx::copy_cursor_destinations) {
        if (destination.name == name) {
            return destination.destination;
        }
    }
    throw Napi::RangeError::New(info.Env(), "unknown copy cursor destination");
}
/** @brief Resolve a closed copy scroll motion through the immutable C++ catalog. */
tmux_cxx::CopyScrollMotion copy_scroll_motion_arg(const Napi::CallbackInfo &info,
                                                  std::size_t index) {
    const auto name = string_arg(info, index);
    for (const auto &motion : tmux_cxx::copy_scroll_motions) {
        if (motion.name == name) {
            return motion.motion;
        }
    }
    throw Napi::RangeError::New(info.Env(), "unknown copy scroll motion");
}
/** @brief Resolve the requested post-copy selection disposition through the immutable C++ catalog.
 */
tmux_cxx::CopySelectionDisposition copy_selection_disposition_arg(const Napi::CallbackInfo &info,
                                                                  std::size_t index) {
    const auto name = string_arg(info, index);
    for (const auto &disposition : tmux_cxx::copy_selection_dispositions) {
        if (disposition.name == name) {
            return disposition.disposition;
        }
    }
    throw Napi::RangeError::New(info.Env(), "unknown copy selection disposition");
}

/** @brief Copy a byte array on the JavaScript thread before admitting asynchronous work. */
std::string bytes_arg(const Napi::CallbackInfo &info, std::size_t index) {
    if (index >= info.Length() || !info[index].IsTypedArray()) {
        throw Napi::TypeError::New(info.Env(), "expected a Uint8Array or Buffer");
    }
    auto typed_array = info[index].As<Napi::TypedArray>();
    if (typed_array.TypedArrayType() != napi_uint8_array) {
        throw Napi::TypeError::New(info.Env(), "expected a Uint8Array or Buffer");
    }
    auto bytes = info[index].As<Napi::Uint8Array>();
    if (bytes.ElementLength() == 0) {
        return {};
    }
    return {reinterpret_cast<const char *>(bytes.Data()), bytes.ElementLength()};
}

/** @brief Expose one native session observer without blocking the JavaScript thread. */
class NodeSessionEventStream : public Napi::ObjectWrap<NodeSessionEventStream> {
  public:
    /** @brief Adopt the internal shared state supplied by subscription completion. */
    explicit NodeSessionEventStream(const Napi::CallbackInfo &info)
        : Napi::ObjectWrap<NodeSessionEventStream>(info) {
        if (info.Length() != 1 || !info[0].IsExternal()) {
            throw Napi::TypeError::New(info.Env(),
                                       "SessionEventStream is created by subscribeSessions");
        }
        auto holder = info[0].As<Napi::External<std::shared_ptr<NodeSessionStreamState>>>().Data();
        state_ = *holder;
    }
    /** @brief Cancel an admitted wait before JavaScript releases this wrapper. */
    ~NodeSessionEventStream() override {
        state_->stream->close();
        if (state_->pending_scope) {
            state_->owner->scheduler->cancel(state_->pending_scope);
        }
    }

    /** @brief Define the internal stream methods used by the JavaScript ergonomic facade. */
    static Napi::Function define(Napi::Env env) {
        return DefineClass(
            env, "SessionEventStream",
            {
                InstanceAccessor("initial", &NodeSessionEventStream::initial, nullptr),
                InstanceMethod("readNext", &NodeSessionEventStream::read_next),
                InstanceMethod("closeNative", &NodeSessionEventStream::close_native),
            });
    }

  private:
    /** @brief Materialize the atomic creation baseline on the JavaScript thread. */
    Napi::Value initial(const Napi::CallbackInfo &info) {
        return session_observation_object(info.Env(), state_->stream->initial());
    }
    /** @brief Queue one bounded wait and reject overlapping reads of the same cursor. */
    Napi::Value read_next(const Napi::CallbackInfo &info) {
        if (state_->next_pending) {
            throw Napi::Error::New(info.Env(), "SessionEventStream already has a pending read");
        }
        const auto timeout_ms =
            info.Length() > 0 && !info[0].IsUndefined() ? uint32_arg(info, 0) : 500;
        state_->next_pending = true;
        try {
            using Reply = tmux_cxx::Result<std::optional<tmux_cxx::SessionEventStreamItem>>;
            auto reply = std::make_shared<std::optional<Reply>>();
            auto *addon = info.Env().GetInstanceData<NodeAddonState>();
            auto submitted = queue_node_request(
                info.Env(), state_->owner, info.This().As<Napi::Object>(),
                tmux_cxx::WaitSessionEvents::description.name, true, info.Env().Undefined(),
                addon->add_abort_listener.Value(),
                /** @brief Read this observer with a fresh admission-time native scope. */
                [stream = state_->stream, reply,
                 timeout_ms](auto scope) -> std::optional<tmux_cxx::TmuxError> {
                    reply->emplace(stream->next(timeout_ms, std::move(scope)));
                    if (!**reply)
                        return (**reply).error();
                    return std::nullopt;
                },
                /** @brief Translate one completed native item on the JavaScript thread. */
                [reply](Napi::Env env) { return session_event_stream_item_value(env, ***reply); },
                /** @brief Release this observer's read admission after native delivery. */
                [state = state_] {
                    state->next_pending = false;
                    state->pending_scope.reset();
                });
            if (state_->next_pending) {
                state_->pending_scope = submitted.scope;
            }
            return submitted.promise;
        } catch (...) {
            state_->next_pending = false;
            throw;
        }
    }
    /** @brief Cancel the stream synchronously without changing persistent server state. */
    Napi::Value close_native(const Napi::CallbackInfo &info) {
        state_->stream->close();
        if (state_->pending_scope) {
            state_->owner->scheduler->cancel(state_->pending_scope);
        }
        return info.Env().Undefined();
    }

    std::shared_ptr<NodeSessionStreamState> state_; ///< Native lifetime and JS admission guard.
};

Napi::Object
session_event_stream_object(Napi::Env env,
                            const std::shared_ptr<tmux_cxx::SessionEventStream> &stream,
                            const std::shared_ptr<NodeConnectionState> &owner) {
    auto *addon = env.GetInstanceData<NodeAddonState>();
    if (addon == nullptr) {
        throw Napi::Error::New(env, "tmux-cxx addon state is unavailable");
    }
    auto state = std::make_shared<NodeSessionStreamState>(stream, owner);
    owner->observe_stream(stream);
    addon->observe(state);
    auto *holder = new std::shared_ptr<NodeSessionStreamState>(state);
    auto external = Napi::External<std::shared_ptr<NodeSessionStreamState>>::New(
        env, holder,
        /** @brief Release the constructor handoff after the wrapper copies shared state. */
        [](Napi::Env, std::shared_ptr<NodeSessionStreamState> *value) { delete value; });
    return addon->session_stream_constructor.New({external});
}

/** @brief Validate positive integer scheduling limits before allocating native workers. */
NodeRequestLimits connection_limits(const Napi::CallbackInfo &info) {
    NodeRequestLimits limits;
    if (info.Length() < 2 || info[1].IsUndefined())
        return limits;
    if (!info[1].IsObject() || info[1].IsNull()) {
        throw Napi::TypeError::New(info.Env(), "connection options must be an object");
    }
    auto options = info[1].As<Napi::Object>();
    /** @brief Read one positive scheduling bound without coercing JavaScript values. */
    auto bound = [&](const char *name, std::uint32_t fallback) {
        auto value = options.Get(name);
        if (value.IsUndefined())
            return fallback;
        if (!value.IsNumber())
            throw Napi::RangeError::New(info.Env(), "request limits must be positive integers");
        auto number = value.As<Napi::Number>().DoubleValue();
        if (number < 1 || number > std::numeric_limits<std::uint32_t>::max() ||
            std::floor(number) != number) {
            throw Napi::RangeError::New(info.Env(), "request limits must be positive integers");
        }
        return static_cast<std::uint32_t>(number);
    };
    limits.timeout_ms = bound("timeoutMs", 900);
    if (limits.timeout_ms > 900)
        throw Napi::RangeError::New(info.Env(), "timeoutMs must be from 1 through 900");
    limits.max_pending = bound("maxPending", 16);
    limits.request_workers = bound("requestWorkers", 2);
    limits.wait_workers = bound("waitWorkers", 2);
    return limits;
}

/** @brief Adapt JavaScript values and promises to the shared native connection without owning
 * server entities. */
class NodeServerConnection : public Napi::ObjectWrap<NodeServerConnection> {
  public:
    /** @brief Create a connection facade without opening traffic or starting a daemon. */
    explicit NodeServerConnection(const Napi::CallbackInfo &info)
        : Napi::ObjectWrap<NodeServerConnection>(info),
          state_(NodeConnectionState::create(
              info.Env(), string_arg(info, 0), connection_limits(info),
              info.Env().GetInstanceData<NodeAddonState>()->promise_factory.Value())) {}

    /** @brief Cancel and drain local work when JavaScript releases the connection wrapper. */
    ~NodeServerConnection() override { state_->close(); }

    /** @brief Publish the declared connection methods without connecting during addon loading. */
    static Napi::Object initialize(Napi::Env env, Napi::Object exports) {
        exports.Set(
            "ServerConnection",
            DefineClass(
                env, "ServerConnection",
                {
                    InstanceMethod("createSession", &NodeServerConnection::create_session),
                    InstanceMethod("sessions", &NodeServerConnection::sessions),
                    InstanceMethod("bindKey", &NodeServerConnection::bind_key),
                    InstanceMethod("unbindKey", &NodeServerConnection::unbind_key),
                    InstanceMethod("removeKeyTable", &NodeServerConnection::remove_key_table),
                    InstanceMethod("keyTables", &NodeServerConnection::key_tables),
                    InstanceMethod("selectClientKeyTable",
                                   &NodeServerConnection::select_client_key_table),
                    InstanceMethod("setHook", &NodeServerConnection::set_hook),
                    InstanceMethod("appendHook", &NodeServerConnection::append_hook),
                    InstanceMethod("setHookMember", &NodeServerConnection::set_hook_member),
                    InstanceMethod("removeHookMember", &NodeServerConnection::remove_hook_member),
                    InstanceMethod("unsetHook", &NodeServerConnection::unset_hook),
                    InstanceMethod("hooks", &NodeServerConnection::hooks),
                    InstanceMethod("hookDiagnostics", &NodeServerConnection::hook_diagnostics),
                    InstanceMethod("startupConfiguration",
                                   &NodeServerConnection::startup_configuration),
                    InstanceMethod("sessionWindowSelection",
                                   &NodeServerConnection::session_window_selection),
                    InstanceMethod("observeSessions", &NodeServerConnection::observe_sessions),
                    InstanceMethod("subscribeSessions", &NodeServerConnection::subscribe_sessions),
                    InstanceMethod("readSessionEvents", &NodeServerConnection::read_session_events),
                    InstanceMethod("waitSessionEvents", &NodeServerConnection::wait_session_events),
                    InstanceMethod("renameSession", &NodeServerConnection::rename_session),
                    InstanceMethod("killSession", &NodeServerConnection::kill_session),
                    InstanceMethod("clients", &NodeServerConnection::clients),
                    InstanceMethod("stockClientCompatibility",
                                   &NodeServerConnection::stock_client_compatibility),
                    InstanceMethod("attachClient", &NodeServerConnection::attach_client),
                    InstanceMethod("detachClient", &NodeServerConnection::detach_client),
                    InstanceMethod("resizeClient", &NodeServerConnection::resize_client),
                    InstanceMethod("linkWindow", &NodeServerConnection::link_window),
                    InstanceMethod("unlinkWindow", &NodeServerConnection::unlink_window),
                    InstanceMethod("windowLinks", &NodeServerConnection::window_links),
                    InstanceMethod("window", &NodeServerConnection::window),
                    InstanceMethod("renameWindow", &NodeServerConnection::rename_window),
                    InstanceMethod("selectLayout", &NodeServerConnection::select_layout),
                    InstanceMethod("nextLayout", &NodeServerConnection::next_layout),
                    InstanceMethod("previousLayout", &NodeServerConnection::previous_layout),
                    InstanceMethod("setWindowOption", &NodeServerConnection::set_window_option),
                    InstanceMethod("windowOptions", &NodeServerConnection::window_options),
                    InstanceMethod("createWindow", &NodeServerConnection::create_window),
                    InstanceMethod("selectWindow", &NodeServerConnection::select_window),
                    InstanceMethod("nextWindow", &NodeServerConnection::next_window),
                    InstanceMethod("previousWindow", &NodeServerConnection::previous_window),
                    InstanceMethod("splitPane", &NodeServerConnection::split_pane),
                    InstanceMethod("resizePane", &NodeServerConnection::resize_pane),
                    InstanceMethod("resizePaneTo", &NodeServerConnection::resize_pane_to),
                    InstanceMethod("selectPane", &NodeServerConnection::select_pane),
                    InstanceMethod("togglePaneZoom", &NodeServerConnection::toggle_pane_zoom),
                    InstanceMethod("windowZoom", &NodeServerConnection::window_zoom),
                    InstanceMethod("windowLayout", &NodeServerConnection::window_layout),
                    InstanceMethod("panes", &NodeServerConnection::panes),
                    InstanceMethod("setPasteBuffer", &NodeServerConnection::set_paste_buffer),
                    InstanceMethod("addPasteBuffer", &NodeServerConnection::add_paste_buffer),
                    InstanceMethod("pasteBuffers", &NodeServerConnection::paste_buffers),
                    InstanceMethod("readPasteBuffer", &NodeServerConnection::read_paste_buffer),
                    InstanceMethod("deletePasteBuffer", &NodeServerConnection::delete_paste_buffer),
                    InstanceMethod("pasteBufferIntoPane",
                                   &NodeServerConnection::paste_buffer_into_pane),
                    InstanceMethod("pasteTopBuffer", &NodeServerConnection::paste_top_buffer),
                    InstanceMethod("sendPaneInput", &NodeServerConnection::send_pane_input),
                    InstanceMethod("readPaneOutput", &NodeServerConnection::read_pane_output),
                    InstanceMethod("readPaneText", &NodeServerConnection::read_pane_text),
                    InstanceMethod("paneStatus", &NodeServerConnection::pane_status),
                    InstanceMethod("enterCopyMode", &NodeServerConnection::enter_copy_mode),
                    InstanceMethod("moveCopyCursor", &NodeServerConnection::move_copy_cursor),
                    InstanceMethod("moveCopyCursorTo", &NodeServerConnection::move_copy_cursor_to),
                    InstanceMethod("scrollCopyMode", &NodeServerConnection::scroll_copy_mode),
                    InstanceMethod("beginCopySelection",
                                   &NodeServerConnection::begin_copy_selection),
                    InstanceMethod("clearCopySelection",
                                   &NodeServerConnection::clear_copy_selection),
                    InstanceMethod("copySelection", &NodeServerConnection::copy_selection),
                    InstanceMethod("cancelCopyMode", &NodeServerConnection::cancel_copy_mode),
                    InstanceMethod("copyMode", &NodeServerConnection::copy_mode),
                    InstanceMethod("waitPaneOutput", &NodeServerConnection::wait_pane_output),
                    InstanceMethod("waitForSignal", &NodeServerConnection::wait_for_signal),
                    InstanceMethod("signalWaitChannel", &NodeServerConnection::signal_wait_channel),
                    InstanceMethod("lockWaitChannel", &NodeServerConnection::lock_wait_channel),
                    InstanceMethod("unlockWaitChannel", &NodeServerConnection::unlock_wait_channel),
                    InstanceMethod("close", &NodeServerConnection::close),
                    InstanceMethod("closeAsync", &NodeServerConnection::close_async),
                }));
        return exports;
    }

  private:
    /** @brief Admit typed native results using compile-checked operation metadata. */
    template <class Op, class Invoke>
    Napi::Value queue_operation(const Napi::CallbackInfo &info, Invoke invoke) {
        using Contract = tmux_cxx::binding_exposure::NodeOperationContract<Op>;
        using Reply = std::invoke_result_t<Invoke &, tmux_cxx::ServerConnection &>;
        static_assert(std::same_as<typename Reply::value_type, typename Contract::result_type> ||
                      (std::same_as<Op, tmux_cxx::ObserveSessions> &&
                       std::same_as<typename Reply::value_type, tmux_cxx::SessionEventStream>));
        auto reply = std::make_shared<std::optional<Reply>>();
        auto *addon = info.Env().GetInstanceData<NodeAddonState>();
        return queue_node_request(
                   info.Env(), state_, info.This().As<Napi::Object>(), Op::description.name,
                   Contract::may_wait,
                   info.Length() > Contract::parameter_count ? info[Contract::parameter_count]
                                                             : info.Env().Undefined(),
                   addon->add_abort_listener.Value(),
                   /** @brief Invoke one typed operation through its independently cancellable
                    * native view.
                    */
                   [connection = state_->connection, reply, invoke = std::move(invoke)](
                       auto scope) mutable -> std::optional<tmux_cxx::TmuxError> {
                       auto scoped = connection->scoped_request(std::move(scope));
                       reply->emplace(invoke(*scoped));
                       if (!**reply)
                           return (**reply).error();
                       return std::nullopt;
                   },
                   /** @brief Materialize the completed typed result at the JavaScript boundary. */
                   [reply, owner = state_](Napi::Env env) {
                       return to_javascript(env, *to_node_result(std::move(**reply)), owner);
                   })
            .promise;
    }
    /** @copybrief tmux_cxx::ServerConnection::bind_key */
    Napi::Value bind_key(const Napi::CallbackInfo &info) {
        auto table = string_arg(info, 0);
        auto key = string_arg(info, 1);
        auto command_text = string_arg(info, 2);
        auto note = info.Length() <= 3 || info[3].IsNull() || info[3].IsUndefined()
                        ? std::optional<std::string>{}
                        : std::optional{string_arg(info, 3)};
        return queue_operation<tmux_cxx::BindKey>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::bind_key */
            [table = std::move(table), key = std::move(key), command_text = std::move(command_text),
             note = std::move(note)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.bind_key(std::move(table), std::move(key),
                                           std::move(command_text), std::move(note));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::unbind_key */
    Napi::Value unbind_key(const Napi::CallbackInfo &info) {
        auto table = string_arg(info, 0);
        auto key = string_arg(info, 1);
        return queue_operation<tmux_cxx::UnbindKey>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::unbind_key */
            [table = std::move(table),
             key = std::move(key)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.unbind_key(std::move(table), std::move(key));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::remove_key_table */
    Napi::Value remove_key_table(const Napi::CallbackInfo &info) {
        auto table = string_arg(info, 0);
        return queue_operation<tmux_cxx::RemoveKeyTable>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::remove_key_table */
            [table = std::move(table)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.remove_key_table(std::move(table));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::key_tables */
    Napi::Value key_tables(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ReadKeyTables>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::key_tables */
            [](tmux_cxx::ServerConnection &connection) { return connection.key_tables(); });
    }
    /** @copybrief tmux_cxx::ServerConnection::select_client_key_table */
    Napi::Value select_client_key_table(const Napi::CallbackInfo &info) {
        const auto client = tmux_cxx::ClientId{id_arg(info, 0)};
        auto table = string_arg(info, 1);
        return queue_operation<tmux_cxx::SelectClientKeyTable>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::select_client_key_table */
            [client, table = std::move(table)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.select_client_key_table(client, std::move(table));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::set_hook */
    Napi::Value set_hook(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        auto name = string_arg(info, 1);
        auto command_text =
            info[2].IsNull() ? std::optional<std::string>{} : std::optional{string_arg(info, 2)};
        return queue_operation<tmux_cxx::SetHook>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::set_hook */
            [owner, name = std::move(name), command_text = std::move(command_text)](
                tmux_cxx::ServerConnection &connection) mutable {
                return connection.set_hook(owner, std::move(name), std::move(command_text));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::append_hook */
    Napi::Value append_hook(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        auto name = string_arg(info, 1);
        auto command_text = string_arg(info, 2);
        return queue_operation<tmux_cxx::AppendHook>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::append_hook */
            [owner, name = std::move(name), command_text = std::move(command_text)](
                tmux_cxx::ServerConnection &connection) mutable {
                return connection.append_hook(owner, std::move(name), std::move(command_text));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::set_hook_member */
    Napi::Value set_hook_member(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        auto name = string_arg(info, 1);
        auto index = uint32_arg(info, 2);
        auto command_text = string_arg(info, 3);
        return queue_operation<tmux_cxx::SetHookMember>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::set_hook_member */
            [owner, name = std::move(name), index, command_text = std::move(command_text)](
                tmux_cxx::ServerConnection &connection) mutable {
                return connection.set_hook_member(owner, std::move(name), index,
                                                  std::move(command_text));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::remove_hook_member */
    Napi::Value remove_hook_member(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        auto name = string_arg(info, 1);
        auto index = uint32_arg(info, 2);
        return queue_operation<tmux_cxx::RemoveHookMember>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::remove_hook_member */
            [owner, name = std::move(name), index](tmux_cxx::ServerConnection &connection) mutable {
                return connection.remove_hook_member(owner, std::move(name), index);
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::unset_hook */
    Napi::Value unset_hook(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        auto name = string_arg(info, 1);
        return queue_operation<tmux_cxx::UnsetHook>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::unset_hook */
            [owner, name = std::move(name)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.unset_hook(owner, std::move(name));
            });
    }
    /** @copybrief tmux_cxx::ServerConnection::hook_diagnostics */
    Napi::Value hook_diagnostics(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ReadHookDiagnostics>(
            info, /** @copybrief tmux_cxx::ServerConnection::hook_diagnostics */
            [](tmux_cxx::ServerConnection &connection) { return connection.hook_diagnostics(); });
    }
    /** @copybrief tmux_cxx::ServerConnection::hooks */
    Napi::Value hooks(const Napi::CallbackInfo &info) {
        auto owner = hook_owner_arg(info, 0);
        return queue_operation<tmux_cxx::ReadHooks>(
            info,
            /** @copybrief tmux_cxx::ServerConnection::hooks */
            [owner](tmux_cxx::ServerConnection &connection) mutable {
                return connection.hooks(owner);
            });
    }
    /** @brief Copy creation arguments on the JavaScript thread before queuing native work. */
    Napi::Value create_session(const Napi::CallbackInfo &info) {
        auto name = string_arg(info, 0);
        auto command =
            info.Length() > 1 && !info[1].IsUndefined() ? string_arg(info, 1) : "/bin/sh";
        return queue_operation<tmux_cxx::CreateSession>(
            info, /** @copybrief tmux_cxx::ServerConnection::create_session */
            [name, command](tmux_cxx::ServerConnection &connection) {
                return connection.create_session(name, command);
            });
    }
    /** @brief Queue materialized session observation through the shared connection. */
    Napi::Value sessions(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ListSessions>(
            info, /** @copybrief tmux_cxx::ServerConnection::sessions */
            [](tmux_cxx::ServerConnection &connection) { return connection.sessions(); });
    }
    /** @brief Queue a non-destructive observation of startup progress and retained causes. */
    Napi::Value startup_configuration(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ReadStartupConfiguration>(
            info, /** @copybrief tmux_cxx::ServerConnection::startup_configuration */
            [](tmux_cxx::ServerConnection &connection) {
                return connection.startup_configuration();
            });
    }
    /** @brief Observe current and previous window memberships owned by one exact session. */
    Napi::Value session_window_selection(const Napi::CallbackInfo &info) {
        const auto session = tmux_cxx::SessionId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadSessionWindowSelection>(
            info, /** @copybrief tmux_cxx::ServerConnection::session_window_selection */
            [session](tmux_cxx::ServerConnection &connection) {
                return connection.session_window_selection(session);
            });
    }
    /** @brief Queue an atomic session catalog and following event cursor observation. */
    Napi::Value observe_sessions(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ObserveSessions>(
            info, /** @copybrief tmux_cxx::ServerConnection::observe_sessions */
            [](tmux_cxx::ServerConnection &connection) { return connection.observe_sessions(); });
    }
    /** @brief Queue atomic baseline creation and return one owner-scoped native stream. */
    Napi::Value subscribe_sessions(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ObserveSessions>(
            info, /** @copybrief tmux_cxx::ServerConnection::subscribe_sessions */
            [](tmux_cxx::ServerConnection &connection) { return connection.subscribe_sessions(); });
    }
    /** @brief Copy one event cursor before queuing a retained committed-event read. */
    Napi::Value read_session_events(const Napi::CallbackInfo &info) {
        auto cursor = session_event_cursor_arg(info, 0);
        return queue_operation<tmux_cxx::ReadSessionEvents>(
            info, /** @copybrief tmux_cxx::ServerConnection::read_session_events */
            [cursor = std::move(cursor)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.read_session_events(std::move(cursor));
            });
    }
    /** @brief Copy one event cursor and bounded deadline before queuing its asynchronous wait. */
    Napi::Value wait_session_events(const Napi::CallbackInfo &info) {
        auto cursor = session_event_cursor_arg(info, 0);
        const auto timeout_ms =
            info.Length() > 1 && !info[1].IsUndefined() ? uint32_arg(info, 1) : 500;
        return queue_operation<tmux_cxx::WaitSessionEvents>(
            info, /** @copybrief tmux_cxx::ServerConnection::wait_session_events */
            [cursor = std::move(cursor),
             timeout_ms](tmux_cxx::ServerConnection &connection) mutable {
                return connection.wait_session_events(std::move(cursor), timeout_ms);
            });
    }
    /** @brief Copy a session identity and replacement name before queuing rename. */
    Napi::Value rename_session(const Napi::CallbackInfo &info) {
        auto id = tmux_cxx::SessionId{id_arg(info, 0)};
        auto name = string_arg(info, 1);
        return queue_operation<tmux_cxx::RenameSession>(
            info, /** @copybrief tmux_cxx::ServerConnection::rename_session */
            [id, name](tmux_cxx::ServerConnection &connection) {
                return connection.rename_session(id, name);
            });
    }
    /** @brief Queue explicit session deletion after validating its bigint identity. */
    Napi::Value kill_session(const Napi::CallbackInfo &info) {
        auto id = tmux_cxx::SessionId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::KillSession>(
            info, /** @copybrief tmux_cxx::ServerConnection::kill_session */
            [id](tmux_cxx::ServerConnection &connection) { return connection.kill_session(id); });
    }
    /** @brief Queue copied client lifecycle observation through the shared connection. */
    Napi::Value clients(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ListClients>(
            info, /** @copybrief tmux_cxx::ServerConnection::clients */
            [](tmux_cxx::ServerConnection &connection) { return connection.clients(); });
    }
    /** @brief Validate one client identity before queuing its copied stock compatibility report. */
    Napi::Value stock_client_compatibility(const Napi::CallbackInfo &info) {
        const auto client = tmux_cxx::ClientId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadStockClientCompatibility>(
            info, /** @copybrief tmux_cxx::ServerConnection::stock_client_compatibility */
            [client](tmux_cxx::ServerConnection &connection) {
                return connection.stock_client_compatibility(client);
            });
    }
    /** @brief Validate client and session identities before queuing attachment. */
    Napi::Value attach_client(const Napi::CallbackInfo &info) {
        const auto client = tmux_cxx::ClientId{id_arg(info, 0)};
        const auto session = tmux_cxx::SessionId{id_arg(info, 1)};
        return queue_operation<tmux_cxx::AttachClient>(
            info, /** @copybrief tmux_cxx::ServerConnection::attach_client */
            [client, session](tmux_cxx::ServerConnection &connection) {
                return connection.attach_client(client, session);
            });
    }
    /** @brief Validate one client identity before queuing terminal restoration. */
    Napi::Value detach_client(const Napi::CallbackInfo &info) {
        const auto client = tmux_cxx::ClientId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::DetachClient>(
            info, /** @copybrief tmux_cxx::ServerConnection::detach_client */
            [client](tmux_cxx::ServerConnection &connection) {
                return connection.detach_client(client);
            });
    }
    /** @brief Validate one client identity before queuing retained-TTY remeasurement. */
    Napi::Value resize_client(const Napi::CallbackInfo &info) {
        const auto client = tmux_cxx::ClientId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ResizeClient>(
            info, /** @copybrief tmux_cxx::ServerConnection::resize_client */
            [client](tmux_cxx::ServerConnection &connection) {
                return connection.resize_client(client);
            });
    }
    /** @brief Validate shared-window and destination identities before queuing membership creation.
     */
    Napi::Value link_window(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        const auto session = tmux_cxx::SessionId{id_arg(info, 1)};
        const auto index = uint32_arg(info, 2);
        return queue_operation<tmux_cxx::LinkWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::link_window */
            [window, session, index](tmux_cxx::ServerConnection &connection) {
                return connection.link_window(window, session, index);
            });
    }
    /** @brief Queue explicit removal of a validated window membership. */
    Napi::Value unlink_window(const Napi::CallbackInfo &info) {
        const auto id = tmux_cxx::WindowLinkId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::UnlinkWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::unlink_window */
            [id](tmux_cxx::ServerConnection &connection) { return connection.unlink_window(id); });
    }
    /** @brief Queue ordered membership observation for a validated session identity. */
    Napi::Value window_links(const Napi::CallbackInfo &info) {
        const auto session = tmux_cxx::SessionId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ListWindowLinks>(
            info, /** @copybrief tmux_cxx::ServerConnection::window_links */
            [session](tmux_cxx::ServerConnection &connection) {
                return connection.window_links(session);
            });
    }
    /** @brief Queue shared-window observation for a validated bigint identity. */
    Napi::Value window(const Napi::CallbackInfo &info) {
        const auto id = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::window */
            [id](tmux_cxx::ServerConnection &connection) { return connection.window(id); });
    }
    /** @brief Copy a window identity and name before queuing the shared rename operation. */
    Napi::Value rename_window(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        auto name = string_arg(info, 1);
        return queue_operation<tmux_cxx::RenameWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::rename_window */
            [window, name = std::move(name)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.rename_window(window, std::move(name));
            });
    }
    /** @brief Validate window identity and preset before queuing shared layout selection. */
    Napi::Value select_layout(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        const auto preset = window_layout_preset_arg(info, 1);
        return queue_operation<tmux_cxx::SelectLayout>(
            info, /** @copybrief tmux_cxx::ServerConnection::select_layout */
            [window, preset](tmux_cxx::ServerConnection &connection) {
                return connection.select_layout(window, preset);
            });
    }
    /** @brief Validate window identity before queuing the next shared layout preset. */
    Napi::Value next_layout(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::NextLayout>(
            info, /** @copybrief tmux_cxx::ServerConnection::next_layout */
            [window](tmux_cxx::ServerConnection &connection) {
                return connection.next_layout(window);
            });
    }
    /** @brief Validate window identity before queuing the previous shared layout preset. */
    Napi::Value previous_layout(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::PreviousLayout>(
            info, /** @copybrief tmux_cxx::ServerConnection::previous_layout */
            [window](tmux_cxx::ServerConnection &connection) {
                return connection.previous_layout(window);
            });
    }
    /** @brief Own option arguments before queuing a global or shared-window assignment. */
    Napi::Value set_window_option(const Napi::CallbackInfo &info) {
        const auto target = window_option_target_arg(info, 0);
        auto name = string_arg(info, 1);
        auto value = string_arg(info, 2);
        return queue_operation<tmux_cxx::SetWindowOption>(
            info, /** @copybrief tmux_cxx::ServerConnection::set_window_option */
            [target, name = std::move(name),
             value = std::move(value)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.set_window_option(target, std::move(name), std::move(value));
            });
    }
    /** @brief Queue owner-qualified effective options for explicit global or window scope. */
    Napi::Value window_options(const Napi::CallbackInfo &info) {
        const auto target = window_option_target_arg(info, 0);
        return queue_operation<tmux_cxx::ReadWindowOptions>(
            info, /** @copybrief tmux_cxx::ServerConnection::window_options */
            [target](tmux_cxx::ServerConnection &connection) {
                return connection.window_options(target);
            });
    }
    /** @brief Copy creation arguments before queuing a PTY-backed window at an explicit session
     * index. */
    Napi::Value create_window(const Napi::CallbackInfo &info) {
        const auto session = tmux_cxx::SessionId{id_arg(info, 0)};
        const auto index = uint32_arg(info, 1);
        auto name = string_arg(info, 2);
        auto command =
            info.Length() > 3 && !info[3].IsUndefined() ? string_arg(info, 3) : "/bin/sh";
        return queue_operation<tmux_cxx::CreateWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::create_window */
            [session, index, name = std::move(name),
             command = std::move(command)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.create_window(session, index, std::move(name),
                                                std::move(command));
            });
    }
    /** @brief Validate a membership identity before queuing its owning session's window selection.
     */
    Napi::Value select_window(const Napi::CallbackInfo &info) {
        const auto link = tmux_cxx::WindowLinkId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::SelectWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::select_window */
            [link](tmux_cxx::ServerConnection &connection) {
                return connection.select_window(link);
            });
    }
    /** @brief Queue next-window selection for a validated session identity. */
    Napi::Value next_window(const Napi::CallbackInfo &info) {
        const auto session = tmux_cxx::SessionId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::NextWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::next_window */
            [session](tmux_cxx::ServerConnection &connection) {
                return connection.next_window(session);
            });
    }
    /** @brief Queue previous-window selection for a validated session identity. */
    Napi::Value previous_window(const Napi::CallbackInfo &info) {
        const auto session = tmux_cxx::SessionId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::PreviousWindow>(
            info, /** @copybrief tmux_cxx::ServerConnection::previous_window */
            [session](tmux_cxx::ServerConnection &connection) {
                return connection.previous_window(session);
            });
    }
    /** @brief Validate split arguments before queuing pane creation and layout mutation. */
    Napi::Value split_pane(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto orientation = pane_split_orientation_arg(info, 1);
        const auto command = info.Length() > 2 && !info[2].IsUndefined() && !info[2].IsUndefined()
                                 ? string_arg(info, 2)
                                 : "/bin/sh";
        const auto zoom_new_pane = optional_boolean_arg(info, 3);
        return queue_operation<tmux_cxx::SplitPane>(
            info, /** @copybrief tmux_cxx::ServerConnection::split_pane */
            [pane, orientation, command, zoom_new_pane](tmux_cxx::ServerConnection &connection) {
                return connection.split_pane(pane, orientation, command, zoom_new_pane);
            });
    }
    /** @brief Validate border direction and count before queuing shared-window pane resizing. */
    Napi::Value resize_pane(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto direction = pane_resize_direction_arg(info, 1);
        const auto cells = info.Length() > 2 && !info[2].IsUndefined() ? uint32_arg(info, 2) : 1;
        return queue_operation<tmux_cxx::ResizePane>(
            info, /** @copybrief tmux_cxx::ServerConnection::resize_pane */
            [pane, direction, cells](tmux_cxx::ServerConnection &connection) {
                return connection.resize_pane(pane, direction, cells);
            });
    }
    /** @brief Own optional absolute dimensions before queuing the shared pane resize operation. */
    Napi::Value resize_pane_to(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto columns = optional_cell_count_arg(info, 1);
        const auto rows = optional_cell_count_arg(info, 2);
        return queue_operation<tmux_cxx::ResizePaneTo>(
            info, /** @copybrief tmux_cxx::ServerConnection::resize_pane_to */
            [pane, columns, rows](tmux_cxx::ServerConnection &connection) {
                return connection.resize_pane_to(pane, columns, rows);
            });
    }
    /** @brief Queue shared-window pane selection for a validated pane identity. */
    Napi::Value select_pane(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto preserve_zoom = optional_boolean_arg(info, 1);
        return queue_operation<tmux_cxx::SelectPane>(
            info, /** @copybrief tmux_cxx::ServerConnection::select_pane */
            [pane, preserve_zoom](tmux_cxx::ServerConnection &connection) {
                return connection.select_pane(pane, preserve_zoom);
            });
    }
    /** @brief Queue a shared-window zoom toggle for one exact pane identity. */
    Napi::Value toggle_pane_zoom(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::TogglePaneZoom>(
            info, /** @copybrief tmux_cxx::ServerConnection::toggle_pane_zoom */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.toggle_pane_zoom(pane);
            });
    }
    /** @brief Observe the owner-qualified zoom target of one exact shared window. */
    Napi::Value window_zoom(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadWindowZoom>(
            info, /** @copybrief tmux_cxx::ServerConnection::window_zoom */
            [window](tmux_cxx::ServerConnection &connection) {
                return connection.window_zoom(window);
            });
    }
    /** @brief Observe saved and visible canonical layouts for one exact shared window. */
    Napi::Value window_layout(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadWindowLayout>(
            info, /** @copybrief tmux_cxx::ServerConnection::window_layout */
            [window](tmux_cxx::ServerConnection &connection) {
                return connection.window_layout(window);
            });
    }
    /** @brief Queue window-owned pane geometry for a validated window identity. */
    Napi::Value panes(const Napi::CallbackInfo &info) {
        const auto window = tmux_cxx::WindowId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ListPanes>(
            info, /** @copybrief tmux_cxx::ServerConnection::panes */
            [window](tmux_cxx::ServerConnection &connection) { return connection.panes(window); });
    }
    /** @brief Copy one name and byte array before queuing server-global buffer storage. */
    Napi::Value set_paste_buffer(const Napi::CallbackInfo &info) {
        auto name = string_arg(info, 0);
        auto bytes = bytes_arg(info, 1);
        return queue_operation<tmux_cxx::SetPasteBuffer>(
            info, /** @copybrief tmux_cxx::ServerConnection::set_paste_buffer */
            [name, bytes](tmux_cxx::ServerConnection &connection) {
                return connection.set_paste_buffer(name, bytes);
            });
    }
    /** @brief Queue exact byte observation for one copied paste-buffer name. */
    Napi::Value read_paste_buffer(const Napi::CallbackInfo &info) {
        auto name = string_arg(info, 0);
        return queue_operation<tmux_cxx::ReadPasteBuffer>(
            info, /** @copybrief tmux_cxx::ServerConnection::read_paste_buffer */
            [name](tmux_cxx::ServerConnection &connection) {
                return connection.read_paste_buffer(name);
            });
    }
    /** @brief Copy automatic-buffer bytes before queuing native storage. */
    Napi::Value add_paste_buffer(const Napi::CallbackInfo &info) {
        auto bytes = bytes_arg(info, 0);
        return queue_operation<tmux_cxx::AddPasteBuffer>(
            info, /** @copybrief tmux_cxx::ServerConnection::add_paste_buffer */
            [bytes](tmux_cxx::ServerConnection &connection) {
                return connection.add_paste_buffer(bytes);
            });
    }
    /** @brief Queue copied buffer metadata without borrowing server storage. */
    Napi::Value paste_buffers(const Napi::CallbackInfo &info) {
        return queue_operation<tmux_cxx::ListPasteBuffers>(
            info, /** @copybrief tmux_cxx::ServerConnection::paste_buffers */
            [](tmux_cxx::ServerConnection &connection) { return connection.paste_buffers(); });
    }
    /** @brief Queue explicit deletion for one copied paste-buffer name. */
    Napi::Value delete_paste_buffer(const Napi::CallbackInfo &info) {
        auto name = string_arg(info, 0);
        return queue_operation<tmux_cxx::DeletePasteBuffer>(
            info, /** @copybrief tmux_cxx::ServerConnection::delete_paste_buffer */
            [name](tmux_cxx::ServerConnection &connection) {
                return connection.delete_paste_buffer(name);
            });
    }
    /** @brief Validate a pane identity and queue one copied named buffer for program input. */
    Napi::Value paste_buffer_into_pane(const Napi::CallbackInfo &info) {
        auto name = string_arg(info, 0);
        const auto pane = tmux_cxx::PaneId{id_arg(info, 1)};
        return queue_operation<tmux_cxx::PasteBufferIntoPane>(
            info, /** @copybrief tmux_cxx::ServerConnection::paste_buffer_into_pane */
            [name, pane](tmux_cxx::ServerConnection &connection) {
                return connection.paste_buffer_into_pane(name, pane);
            });
    }
    /** @brief Queue default automatic paste for a validated pane identity. */
    Napi::Value paste_top_buffer(const Napi::CallbackInfo &info) {
        auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::PasteTopBuffer>(
            info, /** @copybrief tmux_cxx::ServerConnection::paste_top_buffer */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.paste_top_buffer(pane);
            });
    }
    /** @brief Copy raw program-input bytes before queuing their delivery. */
    Napi::Value send_pane_input(const Napi::CallbackInfo &info) {
        auto id = tmux_cxx::PaneId{id_arg(info, 0)};
        auto bytes = bytes_arg(info, 1);
        return queue_operation<tmux_cxx::SendPaneInput>(
            info, /** @copybrief tmux_cxx::ServerConnection::send_pane_input */
            [id, bytes](tmux_cxx::ServerConnection &connection) {
                return connection.send_pane_input(id, bytes);
            });
    }
    /** @brief Queue a raw-byte observation for a validated pane identity. */
    Napi::Value read_pane_output(const Napi::CallbackInfo &info) {
        auto id = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadPaneOutput>(
            info, /** @copybrief tmux_cxx::ServerConnection::read_pane_output */
            [id](tmux_cxx::ServerConnection &connection) {
                return connection.read_pane_output(id);
            });
    }
    /** @brief Queue interpreted pane text without exposing terminal or server storage. */
    Napi::Value read_pane_text(const Napi::CallbackInfo &info) {
        const auto id = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadPaneText>(
            info, /** @copybrief tmux_cxx::ServerConnection::read_pane_text */
            [id](tmux_cxx::ServerConnection &connection) { return connection.read_pane_text(id); });
    }
    /** @brief Observe retained history and completed-program state for one exact pane. */
    Napi::Value pane_status(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadPaneStatus>(
            info, /** @copybrief tmux_cxx::ServerConnection::pane_status */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.pane_status(pane);
            });
    }
    /** @brief Freeze retained terminal backing for a pane without replacing an existing mode. */
    Napi::Value enter_copy_mode(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::EnterCopyMode>(
            info, /** @copybrief tmux_cxx::ServerConnection::enter_copy_mode */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.enter_copy_mode(pane);
            });
    }
    /** @brief Move a copy cursor by counted relative cell steps. */
    Napi::Value move_copy_cursor(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto direction = copy_cursor_direction_arg(info, 1);
        const auto count = info.Length() > 2 && !info[2].IsUndefined() && !info[2].IsUndefined()
                               ? uint32_arg(info, 2)
                               : 1;
        return queue_operation<tmux_cxx::MoveCopyCursor>(
            info, /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor */
            [pane, direction, count](tmux_cxx::ServerConnection &connection) {
                return connection.move_copy_cursor(pane, direction, count);
            });
    }
    /** @brief Move a copy cursor directly to a logical-line or history boundary. */
    Napi::Value move_copy_cursor_to(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto destination = copy_cursor_destination_arg(info, 1);
        return queue_operation<tmux_cxx::MoveCopyCursorTo>(
            info, /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor_to */
            [pane, destination](tmux_cxx::ServerConnection &connection) {
                return connection.move_copy_cursor_to(pane, destination);
            });
    }
    /** @brief Scroll a frozen copy viewport by counted line or page steps. */
    Napi::Value scroll_copy_mode(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto motion = copy_scroll_motion_arg(info, 1);
        const auto count = info.Length() > 2 && !info[2].IsUndefined() && !info[2].IsUndefined()
                               ? uint32_arg(info, 2)
                               : 1;
        return queue_operation<tmux_cxx::ScrollCopyMode>(
            info, /** @copybrief tmux_cxx::ServerConnection::scroll_copy_mode */
            [pane, motion, count](tmux_cxx::ServerConnection &connection) {
                return connection.scroll_copy_mode(pane, motion, count);
            });
    }
    /** @brief Begin character selection at the frozen copy cursor. */
    Napi::Value begin_copy_selection(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::BeginCopySelection>(
            info, /** @copybrief tmux_cxx::ServerConnection::begin_copy_selection */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.begin_copy_selection(pane);
            });
    }
    /** @brief Clear character selection while retaining copy mode and its backing. */
    Napi::Value clear_copy_selection(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ClearCopySelection>(
            info, /** @copybrief tmux_cxx::ServerConnection::clear_copy_selection */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.clear_copy_selection(pane);
            });
    }
    /** @brief Store selected cells in an automatic buffer before applying the requested mode
     * disposition. */
    Napi::Value copy_selection(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        const auto disposition =
            info.Length() > 1 && !info[1].IsUndefined() && !info[1].IsUndefined()
                ? copy_selection_disposition_arg(info, 1)
                : tmux_cxx::CopySelectionDisposition::clear_selection;
        return queue_operation<tmux_cxx::CopySelection>(
            info, /** @copybrief tmux_cxx::ServerConnection::copy_selection */
            [pane, disposition](tmux_cxx::ServerConnection &connection) {
                return connection.copy_selection(pane, disposition);
            });
    }
    /** @brief Leave copy mode and display the current program screen. */
    Napi::Value cancel_copy_mode(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::CancelCopyMode>(
            info, /** @copybrief tmux_cxx::ServerConnection::cancel_copy_mode */
            [pane](tmux_cxx::ServerConnection &connection) {
                return connection.cancel_copy_mode(pane);
            });
    }
    /** @brief Observe frozen copy state separately from live program terminal facts. */
    Napi::Value copy_mode(const Napi::CallbackInfo &info) {
        const auto pane = tmux_cxx::PaneId{id_arg(info, 0)};
        return queue_operation<tmux_cxx::ReadCopyMode>(
            info, /** @copybrief tmux_cxx::ServerConnection::copy_mode */
            [pane](tmux_cxx::ServerConnection &connection) { return connection.copy_mode(pane); });
    }
    /** @brief Copy wait arguments on the JavaScript thread; shared C++ validates the deadline and
     * pattern. */
    Napi::Value wait_pane_output(const Napi::CallbackInfo &info) {
        auto id = tmux_cxx::PaneId{id_arg(info, 0)};
        auto needle = bytes_arg(info, 1);
        std::uint32_t timeout_ms = 500;
        if (info.Length() > 2 && !info[2].IsUndefined()) {
            timeout_ms = uint32_arg(info, 2);
        }
        return queue_operation<tmux_cxx::WaitPaneOutput>(
            info, /** @copybrief tmux_cxx::ServerConnection::wait_pane_output */
            [id, needle, timeout_ms](tmux_cxx::ServerConnection &connection) {
                return connection.wait_pane_output(id, needle, timeout_ms);
            });
    }
    /** @brief Copy a channel name and bounded duration before queuing a named signal wait. */
    Napi::Value wait_for_signal(const Napi::CallbackInfo &info) {
        auto channel = string_arg(info, 0);
        const auto timeout_ms =
            info.Length() > 1 && !info[1].IsUndefined() ? uint32_arg(info, 1) : 750;
        return queue_operation<tmux_cxx::WaitForSignal>(
            info, /** @copybrief tmux_cxx::ServerConnection::wait_for_signal */
            [channel = std::move(channel),
             timeout_ms](tmux_cxx::ServerConnection &connection) mutable {
                return connection.wait_for_signal(std::move(channel), timeout_ms);
            });
    }
    /** @brief Copy a channel name before queuing its server-global signal transition. */
    Napi::Value signal_wait_channel(const Napi::CallbackInfo &info) {
        auto channel = string_arg(info, 0);
        return queue_operation<tmux_cxx::SignalWaitChannel>(
            info, /** @copybrief tmux_cxx::ServerConnection::signal_wait_channel */
            [channel = std::move(channel)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.signal_wait_channel(std::move(channel));
            });
    }
    /** @brief Copy a channel name and bounded duration before queuing named lock acquisition. */
    Napi::Value lock_wait_channel(const Napi::CallbackInfo &info) {
        auto channel = string_arg(info, 0);
        const auto timeout_ms =
            info.Length() > 1 && !info[1].IsUndefined() ? uint32_arg(info, 1) : 750;
        return queue_operation<tmux_cxx::LockWaitChannel>(
            info, /** @copybrief tmux_cxx::ServerConnection::lock_wait_channel */
            [channel = std::move(channel),
             timeout_ms](tmux_cxx::ServerConnection &connection) mutable {
                return connection.lock_wait_channel(std::move(channel), timeout_ms);
            });
    }
    /** @brief Copy a channel name before queuing explicit server-global lock release. */
    Napi::Value unlock_wait_channel(const Napi::CallbackInfo &info) {
        auto channel = string_arg(info, 0);
        return queue_operation<tmux_cxx::UnlockWaitChannel>(
            info, /** @copybrief tmux_cxx::ServerConnection::unlock_wait_channel */
            [channel = std::move(channel)](tmux_cxx::ServerConnection &connection) mutable {
                return connection.unlock_wait_channel(std::move(channel));
            });
    }
    /** @brief Close admission synchronously while preserving persistent server sessions. */
    Napi::Value close(const Napi::CallbackInfo &info) {
        state_->close();
        return info.Env().Undefined();
    }
    /** @brief Await owned native retirement without blocking the JavaScript thread. */
    Napi::Value close_async(const Napi::CallbackInfo &info) {
        return state_->close_async(info.Env());
    }
    std::shared_ptr<NodeConnectionState> state_; ///< Local request and cleanup ownership.
};
/** @brief Export the native connection adapter on the JavaScript thread. */
Napi::Object initialize_addon(Napi::Env env, Napi::Object exports) {
    auto addon = std::make_unique<NodeAddonState>();
    auto session_stream = NodeSessionEventStream::define(env);
    addon->session_stream_constructor = Napi::Persistent(session_stream);
    exports.Set("SessionEventStream", session_stream);
    exports.Set("configureRequestRuntime",
                Napi::Function::New(
                    env, /** @brief Retain Node's cancellation registration and promise
                            factory before connections can admit requests. */
                    [](const Napi::CallbackInfo &info) {
                        if (info.Length() != 2 || !info[0].IsFunction() || !info[1].IsFunction()) {
                            throw Napi::TypeError::New(info.Env(),
                                                       "expected Node request runtime functions");
                        }
                        auto *state = info.Env().GetInstanceData<NodeAddonState>();
                        state->add_abort_listener = Napi::Persistent(info[0].As<Napi::Function>());
                        state->promise_factory = Napi::Persistent(info[1].As<Napi::Function>());
                    }));
    env.SetInstanceData(addon.release());
    return NodeServerConnection::initialize(env, exports);
}
} // namespace

NODE_API_MODULE(tmux_cxx, initialize_addon)
