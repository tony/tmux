#include "binding_documentation.hpp"
#include "hook_diagnostics.hpp"
#include <tmux_cxx/connection/native_request_scope.hpp>
#include <tmux_cxx/connection/server_connection.hpp>
#include <tmux_cxx/window/layout_preset.hpp>

#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/unique_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>

#include <chrono>
#include <stdexcept>

namespace nb = nanobind;
namespace {
/** @brief Carry a native tmux failure until nanobind translates it while holding the GIL. */
class PythonTmuxError : public std::runtime_error {
  public:
    /** @brief Retain the native classification and request context for Python exception
     * translation. */
    explicit PythonTmuxError(tmux_cxx::TmuxError error)
        : std::runtime_error(error.message), failure(std::move(error)) {}
    tmux_cxx::TmuxError failure; ///< Owned native classification and request context.
};
/** @brief Move a successful native value or preserve its tmux failure as an exception. */
template <class T> T unwrap(tmux_cxx::Result<T> result) {
    if (!result) {
        throw PythonTmuxError(result.error());
    }
    return std::move(*result);
}
/** @brief Translate an unsuccessful mutation without discarding native error context. */
void unwrap(tmux_cxx::Result<void> result) {
    if (!result) {
        throw PythonTmuxError(result.error());
    }
}
/** @brief Translate None to global defaults or retain one exact shared-window identity. */
tmux_cxx::WindowOptionTarget window_option_target(std::optional<std::uint64_t> window) {
    return window ? tmux_cxx::WindowOptionTarget{tmux_cxx::WindowId{*window}}
                  : tmux_cxx::WindowOptionTarget{tmux_cxx::GlobalWindowOptions{}};
}
} // namespace

/** @brief Export native values and connection operations without starting or connecting a server.
 */
NB_MODULE(_native, module) {
    namespace docs = tmux_cxx::binding_documentation;
    using tmux_cxx::ClientId;
    using tmux_cxx::ClientSnapshot;
    using tmux_cxx::CommandOutputSource;
    using tmux_cxx::CopyCursorDestination;
    using tmux_cxx::CopyCursorDirection;
    using tmux_cxx::CopyModeSnapshot;
    using tmux_cxx::CopyModeStateSnapshot;
    using tmux_cxx::CopyPosition;
    using tmux_cxx::CopyScrollMotion;
    using tmux_cxx::CopySelectionDisposition;
    using tmux_cxx::CopySelectionSnapshot;
    using tmux_cxx::NativeRequestEffects;
    using tmux_cxx::NativeRequestScope;
    using tmux_cxx::PaneId;
    using tmux_cxx::PaneResizeDirection;
    using tmux_cxx::PaneSnapshot;
    using tmux_cxx::PaneSplitOrientation;
    using tmux_cxx::PaneStatusSnapshot;
    using tmux_cxx::PaneTextSnapshot;
    using tmux_cxx::PasteBufferSnapshot;
    using tmux_cxx::ProgramHistorySource;
    using tmux_cxx::ServerConnection;
    using tmux_cxx::SessionClosedEvent;
    using tmux_cxx::SessionCreatedEvent;
    using tmux_cxx::SessionEventBatch;
    using tmux_cxx::SessionEventCursor;
    using tmux_cxx::SessionEventGap;
    using tmux_cxx::SessionEventRecord;
    using tmux_cxx::SessionEventStream;
    using tmux_cxx::SessionId;
    using tmux_cxx::SessionObservation;
    using tmux_cxx::SessionRenamedEvent;
    using tmux_cxx::SessionSnapshot;
    using tmux_cxx::SessionWindowSelectionSnapshot;
    using tmux_cxx::StartupConfigurationPhase;
    using tmux_cxx::StartupConfigurationSnapshot;
    using tmux_cxx::StockConnectionCompatibility;
    using tmux_cxx::WindowLayoutPreset;
    using tmux_cxx::WindowLayoutSnapshot;
    using tmux_cxx::WindowLinkSnapshot;
    using tmux_cxx::WindowModeKeys;
    using tmux_cxx::WindowOptionsSnapshot;
    using tmux_cxx::WindowSnapshot;
    using tmux_cxx::WindowZoomSnapshot;
    nb::enum_<NativeRequestEffects>(module, "NativeRequestEffects")
        .value("NONE", NativeRequestEffects::none)
        .value("POSSIBLE", NativeRequestEffects::possible)
        .value("REPORTED_SUCCESS", NativeRequestEffects::reported_success);
    nb::class_<NativeRequestScope>(module, "NativeRequestScope", docs::native_request_scope_type)
        .def(nb::init<std::uint32_t>(), nb::arg("timeout_ms") = 900,
             docs::native_request_scope_nativerequestscope)
        .def("cancel", &NativeRequestScope::cancel, docs::native_request_scope_cancel)
        .def("effects", &NativeRequestScope::effects, docs::native_request_scope_effects)
        .def(
            "expired", /** @brief Report whether this request's original C++ deadline has expired.
                        */
            [](const NativeRequestScope &scope) {
                return std::chrono::steady_clock::now() >= scope.deadline();
            },
            "Report whether this request's original C++ deadline has expired.")
        .def(
            "cancelled", /** @brief Report cancellation requested for this native request alone. */
            [](const NativeRequestScope &scope) { return scope.stop_token().stop_requested(); },
            "Report cancellation requested for this native request alone.");
    nb::enum_<PaneSplitOrientation>(module, "PaneSplitOrientation")
        .value("LEFT_RIGHT", PaneSplitOrientation::left_right)
        .value("TOP_BOTTOM", PaneSplitOrientation::top_bottom);
    nb::enum_<PaneResizeDirection>(module, "PaneResizeDirection")
        .value("LEFT", PaneResizeDirection::left)
        .value("RIGHT", PaneResizeDirection::right)
        .value("UP", PaneResizeDirection::up)
        .value("DOWN", PaneResizeDirection::down);
    nb::enum_<WindowLayoutPreset>(module, "WindowLayoutPreset")
        .value("EVEN_HORIZONTAL", WindowLayoutPreset::even_horizontal)
        .value("EVEN_VERTICAL", WindowLayoutPreset::even_vertical)
        .value("MAIN_HORIZONTAL", WindowLayoutPreset::main_horizontal)
        .value("MAIN_HORIZONTAL_MIRRORED", WindowLayoutPreset::main_horizontal_mirrored)
        .value("MAIN_VERTICAL", WindowLayoutPreset::main_vertical)
        .value("MAIN_VERTICAL_MIRRORED", WindowLayoutPreset::main_vertical_mirrored)
        .value("TILED", WindowLayoutPreset::tiled);
    nb::enum_<WindowModeKeys>(module, "WindowModeKeys")
        .value("EMACS", WindowModeKeys::emacs)
        .value("VI", WindowModeKeys::vi);
    nb::class_<tmux_cxx::GlobalSessionHooks>(module, "GlobalSessionHooks",
                                             docs::global_session_hooks_type)
        .def(nb::init<>(), docs::global_session_hooks_type);
    nb::class_<tmux_cxx::GlobalWindowHooks>(module, "GlobalWindowHooks",
                                            docs::global_window_hooks_type)
        .def(nb::init<>(), docs::global_window_hooks_type);
    nb::class_<tmux_cxx::SessionHooks>(module, "SessionHooks", docs::session_hooks_type)
        .def(
            "__init__", /** @brief Select local hook assignments through an exact entity identity.
                         */
            [](tmux_cxx::SessionHooks *self, std::uint64_t session) {
                new (self) tmux_cxx::SessionHooks{tmux_cxx::SessionId{session}};
            },
            nb::arg("session"), docs::session_hooks_type)
        .def_prop_ro(
            "session", /** @brief Copy the selected hook owner's numeric identity. */
            [](const tmux_cxx::SessionHooks &self) { return self.session.value; },
            docs::session_hooks_session);
    nb::class_<tmux_cxx::WindowHooks>(module, "WindowHooks", docs::window_hooks_type)
        .def(
            "__init__", /** @brief Select local hook assignments through an exact entity identity.
                         */
            [](tmux_cxx::WindowHooks *self, std::uint64_t window) {
                new (self) tmux_cxx::WindowHooks{tmux_cxx::WindowId{window}};
            },
            nb::arg("window"), docs::window_hooks_type)
        .def_prop_ro(
            "window", /** @brief Copy the selected hook owner's numeric identity. */
            [](const tmux_cxx::WindowHooks &self) { return self.window.value; },
            docs::window_hooks_window);
    nb::class_<tmux_cxx::PaneHooks>(module, "PaneHooks", docs::pane_hooks_type)
        .def(
            "__init__", /** @brief Select local hook assignments through an exact entity identity.
                         */
            [](tmux_cxx::PaneHooks *self, std::uint64_t pane) {
                new (self) tmux_cxx::PaneHooks{tmux_cxx::PaneId{pane}};
            },
            nb::arg("pane"), docs::pane_hooks_type)
        .def_prop_ro(
            "pane", /** @brief Copy the selected hook owner's numeric identity. */
            [](const tmux_cxx::PaneHooks &self) { return self.pane.value; }, docs::pane_hooks_pane);
    nb::class_<tmux_cxx::CommandSnapshot>(module, "CommandSnapshot", docs::command_snapshot_type)
        .def_ro("name", &tmux_cxx::CommandSnapshot::name, docs::command_snapshot_name)
        .def_prop_ro(
            "arguments", /** @brief Copy decoded command arguments without interpreting their bytes
                            as UTF-8. */
            [](const tmux_cxx::CommandSnapshot &self) -> nb::typed<nb::list, nb::bytes> {
                nb::list values;
                for (const auto &argument : self.arguments)
                    values.append(nb::bytes(argument.data(), argument.size()));
                return values;
            },
            docs::command_snapshot_arguments);
    nb::class_<tmux_cxx::KeyBindingSnapshot>(module, "KeyBindingSnapshot", docs::key_binding_type)
        .def_ro("key", &tmux_cxx::KeyBindingSnapshot::key, docs::key_binding_key)
        .def_ro("note", &tmux_cxx::KeyBindingSnapshot::note, docs::key_binding_note)
        .def_ro("commands", &tmux_cxx::KeyBindingSnapshot::commands, docs::key_binding_commands);
    nb::class_<tmux_cxx::KeyTableSnapshot>(module, "KeyTableSnapshot", docs::key_table_type)
        .def_ro("name", &tmux_cxx::KeyTableSnapshot::name, docs::key_table_name)
        .def_ro("bindings", &tmux_cxx::KeyTableSnapshot::bindings, docs::key_table_bindings);
    nb::class_<tmux_cxx::KeyTablesSnapshot>(module, "KeyTablesSnapshot", docs::key_tables_type)
        .def_ro("server_instance", &tmux_cxx::KeyTablesSnapshot::server_instance,
                docs::key_tables_server_instance)
        .def_ro("tables", &tmux_cxx::KeyTablesSnapshot::tables, docs::key_tables_tables);
    nb::class_<tmux_cxx::HookMemberSnapshot>(module, "HookMemberSnapshot", docs::hook_member_type)
        .def_ro("index", &tmux_cxx::HookMemberSnapshot::index, docs::hook_member_index)
        .def_ro("commands", &tmux_cxx::HookMemberSnapshot::commands, docs::hook_member_commands);
    nb::class_<tmux_cxx::HookSnapshot>(module, "HookSnapshot", docs::hook_type)
        .def_ro("name", &tmux_cxx::HookSnapshot::name, docs::hook_name)
        .def_ro("scope", &tmux_cxx::HookSnapshot::scope, docs::hook_scope)
        .def_ro("members", &tmux_cxx::HookSnapshot::members, docs::hook_members);
    nb::class_<tmux_cxx::HookTableSnapshot>(module, "HookTableSnapshot", docs::hook_table_type)
        .def_ro("server_instance", &tmux_cxx::HookTableSnapshot::server_instance,
                docs::hook_table_server_instance)
        .def_ro("owner", &tmux_cxx::HookTableSnapshot::owner, docs::hook_table_owner)
        .def_ro("hooks", &tmux_cxx::HookTableSnapshot::hooks, docs::hook_table_hooks);
    nb::enum_<tmux_cxx::HookScope>(module, "HookScope")
        .value("SESSION", tmux_cxx::HookScope::session)
        .value("WINDOW", tmux_cxx::HookScope::window)
        .value("PANE", tmux_cxx::HookScope::pane);
    nb::enum_<StartupConfigurationPhase>(module, "StartupConfigurationPhase")
        .value("DISABLED", StartupConfigurationPhase::disabled)
        .value("CONFIGURED", StartupConfigurationPhase::configured)
        .value("RUNNING", StartupConfigurationPhase::running)
        .value("COMPLETE", StartupConfigurationPhase::complete);
    nb::class_<StartupConfigurationSnapshot>(module, "StartupConfigurationSnapshot",
                                             docs::startup_configuration_type)
        .def_ro("server_instance", &StartupConfigurationSnapshot::server_instance,
                docs::startup_configuration_server_instance)
        .def_ro("phase", &StartupConfigurationSnapshot::phase, docs::startup_configuration_phase)
        .def_ro("causes", &StartupConfigurationSnapshot::causes, docs::startup_configuration_causes)
        .def_ro("causes_truncated", &StartupConfigurationSnapshot::causes_truncated,
                docs::startup_configuration_causes_truncated);
    nb::enum_<CopyCursorDirection>(module, "CopyCursorDirection")
        .value("LEFT", CopyCursorDirection::left)
        .value("RIGHT", CopyCursorDirection::right)
        .value("UP", CopyCursorDirection::up)
        .value("DOWN", CopyCursorDirection::down);
    nb::enum_<CopyCursorDestination>(module, "CopyCursorDestination")
        .value("LINE_START", CopyCursorDestination::line_start)
        .value("LINE_END", CopyCursorDestination::line_end)
        .value("HISTORY_START", CopyCursorDestination::history_start)
        .value("HISTORY_END", CopyCursorDestination::history_end);
    nb::enum_<CopyScrollMotion>(module, "CopyScrollMotion")
        .value("LINE_UP", CopyScrollMotion::line_up)
        .value("LINE_DOWN", CopyScrollMotion::line_down)
        .value("HALF_PAGE_UP", CopyScrollMotion::half_page_up)
        .value("HALF_PAGE_DOWN", CopyScrollMotion::half_page_down)
        .value("PAGE_UP", CopyScrollMotion::page_up)
        .value("PAGE_DOWN", CopyScrollMotion::page_down);
    nb::enum_<CopySelectionDisposition>(module, "CopySelectionDisposition")
        .value("KEEP_SELECTION", CopySelectionDisposition::keep_selection)
        .value("CLEAR_SELECTION", CopySelectionDisposition::clear_selection)
        .value("CANCEL_MODE", CopySelectionDisposition::cancel_mode);
    auto tmux_error_type = nb::exception<PythonTmuxError>(module, "TmuxError", PyExc_RuntimeError);
    tmux_error_type.attr("effects") = nb::none();
    tmux_cxx::python_binding::bind_hook_diagnostics(module, tmux_error_type);
    nb::register_exception_translator(
        /** @brief Attach the native error classification and operation while holding the GIL. */
        [](const std::exception_ptr &error, void *payload) {
            try {
                std::rethrow_exception(error);
            } catch (const PythonTmuxError &failure) {
                auto exception_type = nb::borrow<nb::object>(static_cast<PyObject *>(payload));
                auto python_error = exception_type(failure.what());
                python_error.attr("code") =
                    std::string(tmux_cxx::tmux_error_code_name(failure.failure.code));
                python_error.attr("operation") = failure.failure.operation;
                python_error.attr("server_instance") = failure.failure.server_instance;
                python_error.attr("effects") = nb::none();
                PyErr_SetObject(exception_type.ptr(), python_error.ptr());
            }
        },
        tmux_error_type.ptr());
    nb::class_<SessionSnapshot>(module, "SessionSnapshot", docs::session_type)
        .def_prop_ro(
            "id", /** @brief Expose the materialized session identity without publishing an entity
                     pointer. */
            [](const SessionSnapshot &snapshot) { return snapshot.id.value; }, docs::session_id)
        .def_prop_ro(
            "window", /** @brief Expose the selected window identity from this snapshot. */
            [](const SessionSnapshot &snapshot) { return snapshot.window.value; },
            docs::session_window)
        .def_prop_ro(
            "link", /** @brief Expose the selected session-to-window link identity from this
                       snapshot. */
            [](const SessionSnapshot &snapshot) { return snapshot.link.value; }, docs::session_link)
        .def_prop_ro(
            "pane", /** @brief Expose the selected pane identity from this snapshot. */
            [](const SessionSnapshot &snapshot) { return snapshot.pane.value; }, docs::session_pane)
        .def_ro("name", &SessionSnapshot::name, docs::session_name)
        .def_ro("revision", &SessionSnapshot::revision, docs::session_revision);
    nb::class_<SessionWindowSelectionSnapshot>(module, "SessionWindowSelectionSnapshot",
                                               docs::session_window_selection_type)
        .def_ro("server_instance", &SessionWindowSelectionSnapshot::server_instance,
                docs::session_window_selection_server_instance)
        .def_prop_ro(
            "session", /** @brief Expose the session owning this window selection history. */
            [](const SessionWindowSelectionSnapshot &snapshot) { return snapshot.session.value; },
            docs::session_window_selection_session)
        .def_prop_ro(
            "current_link", /** @brief Expose the current window membership selected by this
                               session. */
            [](const SessionWindowSelectionSnapshot &snapshot) {
                return snapshot.current_link.value;
            },
            docs::session_window_selection_current_link)
        .def_prop_ro(
            "previous_link", /** @brief Preserve absent previous selection as None at the Python
                                boundary. */
            [](const SessionWindowSelectionSnapshot &snapshot) -> std::optional<std::uint64_t> {
                return snapshot.previous_link ? std::optional{snapshot.previous_link->value}
                                              : std::nullopt;
            },
            docs::session_window_selection_previous_link)
        .def_ro("revision", &SessionWindowSelectionSnapshot::revision,
                docs::session_window_selection_revision);
    nb::class_<SessionEventCursor>(module, "SessionEventCursor", docs::session_event_cursor_type)
        .def_ro("server_instance", &SessionEventCursor::server_instance,
                docs::session_event_cursor_server_instance)
        .def_ro("next_sequence", &SessionEventCursor::next_sequence,
                docs::session_event_cursor_next_sequence);
    nb::class_<SessionObservation>(module, "SessionObservation", docs::session_observation_type)
        .def_ro("sessions", &SessionObservation::sessions, docs::session_observation_sessions)
        .def_ro("next_event", &SessionObservation::next_event,
                docs::session_observation_next_event);
    nb::class_<SessionCreatedEvent>(module, "SessionCreatedEvent", docs::session_created_event_type)
        .def_ro("session", &SessionCreatedEvent::session, docs::session_created_event_session);
    nb::class_<SessionRenamedEvent>(module, "SessionRenamedEvent", docs::session_renamed_event_type)
        .def_prop_ro(
            "session", /** @brief Expose the renamed session identity as an exact Python integer. */
            [](const SessionRenamedEvent &event) { return event.session.value; },
            docs::session_renamed_event_session)
        .def_ro("name", &SessionRenamedEvent::name, docs::session_renamed_event_name)
        .def_ro("revision", &SessionRenamedEvent::revision, docs::session_renamed_event_revision);
    nb::class_<SessionClosedEvent>(module, "SessionClosedEvent", docs::session_closed_event_type)
        .def_prop_ro(
            "session", /** @brief Expose the removed session identity as an exact Python integer. */
            [](const SessionClosedEvent &event) { return event.session.value; },
            docs::session_closed_event_session)
        .def_ro("name", &SessionClosedEvent::name, docs::session_closed_event_name)
        .def_ro("revision", &SessionClosedEvent::revision, docs::session_closed_event_revision);
    nb::class_<SessionEventRecord>(module, "SessionEventRecord", docs::session_event_record_type)
        .def_ro("sequence", &SessionEventRecord::sequence, docs::session_event_record_sequence)
        .def_ro("event", &SessionEventRecord::event, docs::session_event_record_event);
    nb::class_<SessionEventBatch>(module, "SessionEventBatch", docs::session_event_batch_type)
        .def_ro("records", &SessionEventBatch::records, docs::session_event_batch_records)
        .def_ro("next_cursor", &SessionEventBatch::next_cursor,
                docs::session_event_batch_next_cursor);
    nb::class_<SessionEventGap>(module, "SessionEventGap", docs::session_event_gap_type)
        .def_ro("missed_from", &SessionEventGap::missed_from, docs::session_event_gap_missed_from)
        .def_ro("replacement", &SessionEventGap::replacement, docs::session_event_gap_replacement);
    nb::class_<SessionEventStream>(module, "SessionEventStream", docs::session_event_stream_type)
        .def_prop_ro("initial", &SessionEventStream::initial, docs::session_event_stream_initial)
        .def(
            "next", /** @copybrief tmux_cxx::SessionEventStream::next */
            [](SessionEventStream &self, std::uint32_t timeout_ms,
               std::shared_ptr<NativeRequestScope> scope) {
                return unwrap(self.next(timeout_ms, std::move(scope)));
            },
            nb::arg("timeout_ms") = 500, nb::arg("scope").none() = nb::none(),
            docs::session_event_stream_next, nb::call_guard<nb::gil_scoped_release>())
        .def("close", &SessionEventStream::close, docs::session_event_stream_close)
        .def(
            "__enter__", /** @brief Borrow this stream without transferring its cursor. */
            [](SessionEventStream &self) -> SessionEventStream & { return self; },
            nb::rv_policy::reference,
            "Borrow this stream without transferring its observer-owned cursor.")
        .def(
            "__exit__", /** @brief Close this stream without suppressing the context's exception. */
            [](SessionEventStream &self, const nb::object &, const nb::object &,
               const nb::object &) { self.close(); },
            nb::arg("exc_type").none(), nb::arg("exc_value").none(), nb::arg("traceback").none(),
            "Close the stream without suppressing the context's exception.");
    nb::class_<PasteBufferSnapshot>(module, "PasteBufferSnapshot", docs::paste_buffer_type)
        .def_ro("name", &PasteBufferSnapshot::name, docs::paste_buffer_name)
        .def_ro("byte_count", &PasteBufferSnapshot::byte_count, docs::paste_buffer_byte_count)
        .def_ro("automatic", &PasteBufferSnapshot::automatic, docs::paste_buffer_automatic)
        .def_ro("revision", &PasteBufferSnapshot::revision, docs::paste_buffer_revision);
    nb::class_<WindowOptionsSnapshot>(module, "WindowOptionsSnapshot", docs::window_options_type)
        .def_ro("server_instance", &WindowOptionsSnapshot::server_instance,
                docs::window_options_server_instance)
        .def_prop_ro(
            "window", /** @brief Copy the observed window identity, preserving None for global
                         defaults. */
            [](const WindowOptionsSnapshot &snapshot) -> std::optional<std::uint64_t> {
                return snapshot.window ? std::optional{snapshot.window->value} : std::nullopt;
            },
            docs::window_options_window)
        .def_ro("mode_keys", &WindowOptionsSnapshot::mode_keys, docs::window_options_mode_keys)
        .def_ro("revision", &WindowOptionsSnapshot::revision, docs::window_options_revision);
    nb::class_<WindowZoomSnapshot>(module, "WindowZoomSnapshot", docs::window_zoom_type)
        .def_ro("server_instance", &WindowZoomSnapshot::server_instance,
                docs::window_zoom_server_instance)
        .def_prop_ro(
            "window", /** @brief Expose the shared window owning this zoom projection. */
            [](const WindowZoomSnapshot &snapshot) { return snapshot.window.value; },
            docs::window_zoom_window)
        .def_prop_ro(
            "pane", /** @brief Copy the fullscreen pane identity, preserving None for an unzoomed
                       window. */
            [](const WindowZoomSnapshot &snapshot) -> std::optional<std::uint64_t> {
                return snapshot.pane ? std::optional{snapshot.pane->value} : std::nullopt;
            },
            docs::window_zoom_pane)
        .def_ro("revision", &WindowZoomSnapshot::revision, docs::window_zoom_revision);
    nb::class_<WindowLayoutSnapshot>(module, "WindowLayoutSnapshot", docs::window_layout_type)
        .def_ro("server_instance", &WindowLayoutSnapshot::server_instance,
                docs::window_layout_server_instance)
        .def_prop_ro(
            "window", /** @brief Expose the shared window owning these canonical layout strings. */
            [](const WindowLayoutSnapshot &snapshot) { return snapshot.window.value; },
            docs::window_layout_window)
        .def_ro("layout", &WindowLayoutSnapshot::layout, docs::window_layout_layout)
        .def_ro("visible_layout", &WindowLayoutSnapshot::visible_layout,
                docs::window_layout_visible_layout)
        .def_ro("revision", &WindowLayoutSnapshot::revision, docs::window_layout_revision);
    nb::class_<WindowSnapshot>(module, "WindowSnapshot", docs::window_type)
        .def_prop_ro(
            "id", /** @brief Expose this snapshot's shared window identity as an exact Python
                     integer. */
            [](const WindowSnapshot &snapshot) { return snapshot.id.value; }, docs::window_id)
        .def_prop_ro(
            "pane", /** @brief Expose the active pane selected by the shared window. */
            [](const WindowSnapshot &snapshot) { return snapshot.pane.value; }, docs::window_pane)
        .def_ro("name", &WindowSnapshot::name, docs::window_name)
        .def_ro("rows", &WindowSnapshot::rows, docs::window_rows)
        .def_ro("columns", &WindowSnapshot::columns, docs::window_columns)
        .def_ro("revision", &WindowSnapshot::revision, docs::window_revision);
    nb::class_<WindowLinkSnapshot>(module, "WindowLinkSnapshot", docs::window_link_type)
        .def_prop_ro(
            "id", /** @brief Expose the membership identity without publishing a server pointer. */
            [](const WindowLinkSnapshot &snapshot) { return snapshot.id.value; },
            docs::window_link_id)
        .def_prop_ro(
            "session", /** @brief Expose the session owning this membership's index. */
            [](const WindowLinkSnapshot &snapshot) { return snapshot.session.value; },
            docs::window_link_session)
        .def_prop_ro(
            "window", /** @brief Expose the shared window retained by this membership. */
            [](const WindowLinkSnapshot &snapshot) { return snapshot.window.value; },
            docs::window_link_window)
        .def_ro("index", &WindowLinkSnapshot::index, docs::window_link_index)
        .def_ro("revision", &WindowLinkSnapshot::revision, docs::window_link_revision);
    nb::class_<PaneSnapshot>(module, "PaneSnapshot", docs::pane_type)
        .def_prop_ro(
            "id", /** @brief Expose the pane identity without publishing a live entity pointer. */
            [](const PaneSnapshot &snapshot) { return snapshot.id.value; }, docs::pane_id)
        .def_prop_ro(
            "window", /** @brief Expose the shared window that owns this pane. */
            [](const PaneSnapshot &snapshot) { return snapshot.window.value; }, docs::pane_window)
        .def_ro("top", &PaneSnapshot::top, docs::pane_top)
        .def_ro("left", &PaneSnapshot::left, docs::pane_left)
        .def_ro("rows", &PaneSnapshot::rows, docs::pane_rows)
        .def_ro("columns", &PaneSnapshot::columns, docs::pane_columns)
        .def_ro("active", &PaneSnapshot::active, docs::pane_active)
        .def_ro("revision", &PaneSnapshot::revision, docs::pane_revision);
    nb::class_<PaneTextSnapshot>(module, "PaneTextSnapshot", docs::pane_text_type)
        .def_prop_ro(
            "pane", /** @brief Expose the observed pane identity without borrowing a server entity.
                     */
            [](const PaneTextSnapshot &snapshot) { return snapshot.pane.value; },
            docs::pane_text_pane)
        .def_ro("server_instance", &PaneTextSnapshot::server_instance,
                docs::pane_text_server_instance)
        .def_ro("revision", &PaneTextSnapshot::revision, docs::pane_text_revision)
        .def_ro("rows", &PaneTextSnapshot::rows, docs::pane_text_rows)
        .def_ro("columns", &PaneTextSnapshot::columns, docs::pane_text_columns)
        .def_ro("cursor_row", &PaneTextSnapshot::cursor_row, docs::pane_text_cursor_row)
        .def_ro("cursor_column", &PaneTextSnapshot::cursor_column, docs::pane_text_cursor_column)
        .def_ro("cursor_visible", &PaneTextSnapshot::cursor_visible, docs::pane_text_cursor_visible)
        .def_ro("alternate_screen", &PaneTextSnapshot::alternate_screen,
                docs::pane_text_alternate_screen)
        .def_ro("complete", &PaneTextSnapshot::complete, docs::pane_text_complete)
        .def_ro("lines", &PaneTextSnapshot::lines, docs::pane_text_lines)
        .def_ro("history_lines", &PaneTextSnapshot::history_lines, docs::pane_text_history_lines)
        .def_ro("history_gap", &PaneTextSnapshot::history_gap, docs::pane_text_history_gap)
        .def_ro("input_open", &PaneTextSnapshot::input_open, docs::pane_text_input_open)
        .def_ro("input_pending", &PaneTextSnapshot::input_pending, docs::pane_text_input_pending);
    nb::class_<PaneStatusSnapshot>(module, "PaneStatusSnapshot", docs::pane_status_type)
        .def_ro("server_instance", &PaneStatusSnapshot::server_instance,
                docs::pane_status_server_instance)
        .def_prop_ro(
            "pane", /** @brief Expose the pane whose retained history and completed-program state
                     * were observed.
                     */
            [](const PaneStatusSnapshot &snapshot) { return snapshot.pane.value; },
            docs::pane_status_pane)
        .def_ro("history_size", &PaneStatusSnapshot::history_size, docs::pane_status_history_size)
        .def_ro("history_limit", &PaneStatusSnapshot::history_limit,
                docs::pane_status_history_limit)
        .def_ro("history_bytes", &PaneStatusSnapshot::history_bytes,
                docs::pane_status_history_bytes)
        .def_ro("dead", &PaneStatusSnapshot::dead, docs::pane_status_dead)
        .def_ro("revision", &PaneStatusSnapshot::revision, docs::pane_status_revision);
    nb::class_<CopyPosition>(module, "CopyPosition", docs::copy_position_type)
        .def_ro("row", &CopyPosition::row, docs::copy_position_row)
        .def_ro("column", &CopyPosition::column, docs::copy_position_column);
    nb::class_<CopySelectionSnapshot>(module, "CopySelectionSnapshot", docs::copy_selection_type)
        .def_ro("anchor", &CopySelectionSnapshot::anchor, docs::copy_selection_anchor)
        .def_ro("end", &CopySelectionSnapshot::end, docs::copy_selection_end);
    nb::class_<ProgramHistorySource>(module, "ProgramHistorySource",
                                     docs::program_history_source_type)
        .def_ro("revision", &ProgramHistorySource::revision, docs::program_history_source_revision)
        .def_ro("history_lines", &ProgramHistorySource::history_lines,
                docs::program_history_source_history_lines)
        .def_ro("alternate_screen", &ProgramHistorySource::alternate_screen,
                docs::program_history_source_alternate_screen)
        .def_ro("complete", &ProgramHistorySource::complete, docs::program_history_source_complete)
        .def_ro("history_gap", &ProgramHistorySource::history_gap,
                docs::program_history_source_history_gap);
    nb::class_<CommandOutputSource>(module, "CommandOutputSource", docs::command_output_source_type)
        .def_ro("revision", &CommandOutputSource::revision, docs::command_output_source_revision)
        .def_ro("complete", &CommandOutputSource::complete, docs::command_output_source_complete)
        .def_ro("prefix_discarded", &CommandOutputSource::prefix_discarded,
                docs::command_output_source_prefix_discarded);
    nb::class_<CopyModeStateSnapshot>(module, "CopyModeStateSnapshot", docs::copy_mode_state_type)
        .def_ro("rows", &CopyModeStateSnapshot::rows, docs::copy_mode_state_rows)
        .def_ro("columns", &CopyModeStateSnapshot::columns, docs::copy_mode_state_columns)
        .def_ro("backing_lines", &CopyModeStateSnapshot::backing_lines,
                docs::copy_mode_state_backing_lines)
        .def_ro("viewport_top", &CopyModeStateSnapshot::viewport_top,
                docs::copy_mode_state_viewport_top)
        .def_ro("cursor", &CopyModeStateSnapshot::cursor, docs::copy_mode_state_cursor)
        .def_ro("selection", &CopyModeStateSnapshot::selection, docs::copy_mode_state_selection)
        .def_ro("source", &CopyModeStateSnapshot::source, docs::copy_mode_state_source)
        .def_ro("mode_keys", &CopyModeStateSnapshot::mode_keys, docs::copy_mode_state_mode_keys)
        .def_ro("highlight_keys", &CopyModeStateSnapshot::highlight_keys,
                docs::copy_mode_state_highlight_keys)
        .def_ro("lines", &CopyModeStateSnapshot::lines, docs::copy_mode_state_lines);
    nb::class_<CopyModeSnapshot>(module, "CopyModeSnapshot", docs::copy_mode_type)
        .def_ro("server_instance", &CopyModeSnapshot::server_instance,
                docs::copy_mode_server_instance)
        .def_prop_ro(
            "pane", /** @brief Materialize the copied pane identity without exposing server storage.
                     */
            [](const CopyModeSnapshot &snapshot) { return snapshot.pane.value; },
            docs::copy_mode_pane)
        .def_ro("display_revision", &CopyModeSnapshot::display_revision,
                docs::copy_mode_display_revision)
        .def_ro("mode", &CopyModeSnapshot::mode, docs::copy_mode_mode);
    nb::class_<ClientSnapshot>(module, "ClientSnapshot", docs::client_type)
        .def_prop_ro(
            "id", /** @brief Expose this connection-lifetime client identity as an exact integer. */
            [](const ClientSnapshot &snapshot) { return snapshot.id.value; }, docs::client_id)
        .def_prop_ro(
            "session", /** @brief Expose the attached session identity or None while detached. */
            [](const ClientSnapshot &snapshot) -> std::optional<std::uint64_t> {
                if (snapshot.session) {
                    return snapshot.session->value;
                }
                return std::nullopt;
            },
            docs::client_session)
        .def_ro("detached_from", &ClientSnapshot::detached_from, docs::client_detached_from)
        .def_ro("identified", &ClientSnapshot::identified, docs::client_identified)
        .def_ro("has_terminal", &ClientSnapshot::has_terminal, docs::client_has_terminal)
        .def_ro("rows", &ClientSnapshot::rows, docs::client_rows)
        .def_ro("columns", &ClientSnapshot::columns, docs::client_columns)
        .def_ro("revision", &ClientSnapshot::revision, docs::client_revision);
    nb::class_<StockConnectionCompatibility>(module, "StockConnectionCompatibility",
                                             docs::stock_connection_compatibility_type)
        .def_ro("profile", &StockConnectionCompatibility::profile,
                docs::stock_connection_compatibility_profile)
        .def_ro("release", &StockConnectionCompatibility::release,
                docs::stock_connection_compatibility_release)
        .def_ro("release_uncertain", &StockConnectionCompatibility::release_uncertain,
                docs::stock_connection_compatibility_release_uncertain)
        .def_prop_ro(
            "direction",
            /** @brief Expose the stable stock adapter role instead of its native enum value. */
            [](const StockConnectionCompatibility &compatibility) {
                return std::string(
                    tmux_cxx::protocol::tmux::protocol_direction_name(compatibility.direction));
            },
            docs::stock_connection_compatibility_direction)
        .def_prop_ro(
            "mode", /** @brief Expose the stable stock connection mode spelling. */
            [](const StockConnectionCompatibility &compatibility) {
                return std::string(
                    tmux_cxx::protocol::tmux::connection_mode_name(compatibility.mode));
            },
            docs::stock_connection_compatibility_mode)
        .def_prop_ro(
            "tier", /** @brief Expose the stable release-support tier spelling. */
            [](const StockConnectionCompatibility &compatibility) {
                return std::string(tmux_cxx::protocol::tmux::support_tier_name(compatibility.tier));
            },
            docs::stock_connection_compatibility_tier)
        .def_prop_ro(
            "support", /** @brief Expose effective capability fidelity as stable text. */
            [](const StockConnectionCompatibility &compatibility) {
                return std::string(
                    tmux_cxx::protocol::tmux::capability_support_name(compatibility.support));
            },
            docs::stock_connection_compatibility_support)
        .def_prop_ro(
            "verification", /** @brief Expose compatibility evidence strength as stable text. */
            [](const StockConnectionCompatibility &compatibility) {
                return std::string(tmux_cxx::protocol::tmux::compatibility_verification_name(
                    compatibility.verification));
            },
            docs::stock_connection_compatibility_verification)
        .def_ro("commands", &StockConnectionCompatibility::commands,
                docs::stock_connection_compatibility_commands)
        .def_ro("quirks", &StockConnectionCompatibility::quirks,
                docs::stock_connection_compatibility_quirks)
        .def_ro("evidence", &StockConnectionCompatibility::evidence,
                docs::stock_connection_compatibility_evidence)
        .def_ro("limitations", &StockConnectionCompatibility::limitations,
                docs::stock_connection_compatibility_limitations);
    nb::class_<ServerConnection>(module, "ServerConnection")
        .def(nb::init<std::string>(), nb::arg("socket"), docs::connection)
        .def(
            "bind_key", /** @copybrief tmux_cxx::ServerConnection::bind_key */
            [](ServerConnection &self, std::string table, std::string key, std::string command_text,
               std::optional<std::string> note) {
                unwrap(self.bind_key(std::move(table), std::move(key), std::move(command_text),
                                     std::move(note)));
            },
            nb::arg("table"), nb::arg("key"), nb::arg("command_text"), nb::arg("note") = nb::none(),
            docs::bind_key, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "unbind_key", /** @copybrief tmux_cxx::ServerConnection::unbind_key */
            [](ServerConnection &self, std::string table, std::string key) {
                return unwrap(self.unbind_key(std::move(table), std::move(key)));
            },
            nb::arg("table"), nb::arg("key"), docs::unbind_key,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "remove_key_table", /** @copybrief tmux_cxx::ServerConnection::remove_key_table */
            [](ServerConnection &self, std::string table) {
                return unwrap(self.remove_key_table(std::move(table)));
            },
            nb::arg("table"), docs::remove_key_table, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "key_tables", /** @copybrief tmux_cxx::ServerConnection::key_tables */
            [](ServerConnection &self) { return unwrap(self.key_tables()); }, docs::key_tables,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "select_client_key_table",
            /** @copybrief tmux_cxx::ServerConnection::select_client_key_table */
            [](ServerConnection &self, std::uint64_t client, std::string table) {
                unwrap(self.select_client_key_table(ClientId{client}, std::move(table)));
            },
            nb::arg("client"), nb::arg("table"), docs::select_client_key_table,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "set_hook", /** @copybrief tmux_cxx::ServerConnection::set_hook */
            [](ServerConnection &self, tmux_cxx::HookOwner owner, std::string name,
               std::optional<std::string> command_text) {
                return unwrap(self.set_hook(owner, std::move(name), std::move(command_text)));
            },
            nb::arg("owner"), nb::arg("name"), nb::arg("command_text"), docs::set_hook,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "append_hook", /** @copybrief tmux_cxx::ServerConnection::append_hook */
            [](ServerConnection &self, tmux_cxx::HookOwner owner, std::string name,
               std::string command_text) {
                return unwrap(self.append_hook(owner, std::move(name), std::move(command_text)));
            },
            nb::arg("owner"), nb::arg("name"), nb::arg("command_text"), docs::append_hook,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "set_hook_member", /** @copybrief tmux_cxx::ServerConnection::set_hook_member */
            [](ServerConnection &self, tmux_cxx::HookOwner owner, std::string name,
               std::uint32_t index, std::string command_text) {
                return unwrap(
                    self.set_hook_member(owner, std::move(name), index, std::move(command_text)));
            },
            nb::arg("owner"), nb::arg("name"), nb::arg("index"), nb::arg("command_text"),
            docs::set_hook_member, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "remove_hook_member", /** @copybrief tmux_cxx::ServerConnection::remove_hook_member */
            [](ServerConnection &self, tmux_cxx::HookOwner owner, std::string name,
               std::uint32_t index) {
                return unwrap(self.remove_hook_member(owner, std::move(name), index));
            },
            nb::arg("owner"), nb::arg("name"), nb::arg("index"), docs::remove_hook_member,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "unset_hook", /** @copybrief tmux_cxx::ServerConnection::unset_hook */
            [](ServerConnection &self, tmux_cxx::HookOwner owner, std::string name) {
                return unwrap(self.unset_hook(owner, std::move(name)));
            },
            nb::arg("owner"), nb::arg("name"), docs::unset_hook,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "hooks", /** @copybrief tmux_cxx::ServerConnection::hooks */
            [](ServerConnection &self, tmux_cxx::HookOwner owner) {
                return unwrap(self.hooks(owner));
            },
            nb::arg("owner"), docs::hooks, nb::call_guard<nb::gil_scoped_release>())
        .def("scoped_request", &ServerConnection::scoped_request, nb::arg("scope"),
             docs::scoped_request)
        .def("observed_server_instance", &ServerConnection::observed_server_instance,
             docs::observed_server_instance)
        .def(
            "hook_diagnostics", /** @copybrief tmux_cxx::ServerConnection::hook_diagnostics */
            [](ServerConnection &self) { return unwrap(self.hook_diagnostics()); },
            docs::hook_diagnostics, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "startup_configuration",
            /** @copybrief tmux_cxx::ServerConnection::startup_configuration */
            [](ServerConnection &self) { return unwrap(self.startup_configuration()); },
            docs::startup_configuration, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "create_session", /** @copybrief tmux_cxx::ServerConnection::create_session */
            [](ServerConnection &self, std::string name, std::string command) {
                return unwrap(self.create_session(std::move(name), std::move(command)));
            },
            nb::arg("name"), nb::arg("command") = "/bin/sh", docs::create_session,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "sessions", /** @copybrief tmux_cxx::ServerConnection::sessions */
            [](ServerConnection &self) { return unwrap(self.sessions()); }, docs::sessions,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "observe_sessions", /** @copybrief tmux_cxx::ServerConnection::observe_sessions */
            [](ServerConnection &self) { return unwrap(self.observe_sessions()); },
            docs::observe_sessions, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "session_window_selection",
            /** @copybrief tmux_cxx::ServerConnection::session_window_selection */
            [](ServerConnection &self, std::uint64_t session) {
                return unwrap(self.session_window_selection(SessionId{session}));
            },
            nb::arg("session"), docs::session_window_selection,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "subscribe_sessions", /** @copybrief tmux_cxx::ServerConnection::subscribe_sessions */
            [](ServerConnection &self) { return unwrap(self.subscribe_sessions()); },
            docs::subscribe_sessions, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "read_session_events", /** @copybrief tmux_cxx::ServerConnection::read_session_events */
            [](ServerConnection &self, SessionEventCursor cursor) {
                return unwrap(self.read_session_events(std::move(cursor)));
            },
            nb::arg("cursor"), docs::read_session_events, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "wait_session_events", /** @copybrief tmux_cxx::ServerConnection::wait_session_events */
            [](ServerConnection &self, SessionEventCursor cursor, std::uint32_t timeout_ms) {
                return unwrap(self.wait_session_events(std::move(cursor), timeout_ms));
            },
            nb::arg("cursor"), nb::arg("timeout_ms") = 500, docs::wait_session_events,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "rename_session", /** @copybrief tmux_cxx::ServerConnection::rename_session */
            [](ServerConnection &self, std::uint64_t id, std::string name) {
                unwrap(self.rename_session(SessionId{id}, std::move(name)));
            },
            nb::arg("id"), nb::arg("name"), docs::rename_session,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "kill_session", /** @copybrief tmux_cxx::ServerConnection::kill_session */
            [](ServerConnection &self, std::uint64_t id) {
                unwrap(self.kill_session(SessionId{id}));
            },
            nb::arg("id"), docs::kill_session, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "clients", /** @copybrief tmux_cxx::ServerConnection::clients */
            [](ServerConnection &self) { return unwrap(self.clients()); }, docs::clients,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "stock_client_compatibility",
            /** @copybrief tmux_cxx::ServerConnection::stock_client_compatibility */
            [](ServerConnection &self, std::uint64_t client) {
                return unwrap(self.stock_client_compatibility(ClientId{client}));
            },
            nb::arg("client"), docs::stock_client_compatibility,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "attach_client", /** @copybrief tmux_cxx::ServerConnection::attach_client */
            [](ServerConnection &self, std::uint64_t client, std::uint64_t session) {
                return unwrap(self.attach_client(ClientId{client}, SessionId{session}));
            },
            nb::arg("client"), nb::arg("session"), docs::attach_client,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "detach_client", /** @copybrief tmux_cxx::ServerConnection::detach_client */
            [](ServerConnection &self, std::uint64_t client) {
                return unwrap(self.detach_client(ClientId{client}));
            },
            nb::arg("client"), docs::detach_client, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "resize_client", /** @copybrief tmux_cxx::ServerConnection::resize_client */
            [](ServerConnection &self, std::uint64_t client) {
                return unwrap(self.resize_client(ClientId{client}));
            },
            nb::arg("client"), docs::resize_client, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "link_window", /** @copybrief tmux_cxx::ServerConnection::link_window */
            [](ServerConnection &self, std::uint64_t window, std::uint64_t session,
               std::uint32_t index) {
                return unwrap(
                    self.link_window(tmux_cxx::WindowId{window}, SessionId{session}, index));
            },
            nb::arg("window"), nb::arg("session"), nb::arg("index"), docs::link_window,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "unlink_window", /** @copybrief tmux_cxx::ServerConnection::unlink_window */
            [](ServerConnection &self, std::uint64_t id) {
                unwrap(self.unlink_window(tmux_cxx::WindowLinkId{id}));
            },
            nb::arg("id"), docs::unlink_window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "window_links", /** @copybrief tmux_cxx::ServerConnection::window_links */
            [](ServerConnection &self, std::uint64_t session) {
                return unwrap(self.window_links(SessionId{session}));
            },
            nb::arg("session"), docs::window_links, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "window", /** @copybrief tmux_cxx::ServerConnection::window */
            [](ServerConnection &self, std::uint64_t id) {
                return unwrap(self.window(tmux_cxx::WindowId{id}));
            },
            nb::arg("id"), docs::window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "rename_window", /** @copybrief tmux_cxx::ServerConnection::rename_window */
            [](ServerConnection &self, std::uint64_t window, std::string name) {
                return unwrap(self.rename_window(tmux_cxx::WindowId{window}, std::move(name)));
            },
            nb::arg("window"), nb::arg("name"), docs::rename_window,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "select_layout", /** @copybrief tmux_cxx::ServerConnection::select_layout */
            [](ServerConnection &self, std::uint64_t window, WindowLayoutPreset preset) {
                return unwrap(self.select_layout(tmux_cxx::WindowId{window}, preset));
            },
            nb::arg("window"), nb::arg("preset"), docs::select_layout,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "next_layout", /** @copybrief tmux_cxx::ServerConnection::next_layout */
            [](ServerConnection &self, std::uint64_t window) {
                return unwrap(self.next_layout(tmux_cxx::WindowId{window}));
            },
            nb::arg("window"), docs::next_layout, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "previous_layout", /** @copybrief tmux_cxx::ServerConnection::previous_layout */
            [](ServerConnection &self, std::uint64_t window) {
                return unwrap(self.previous_layout(tmux_cxx::WindowId{window}));
            },
            nb::arg("window"), docs::previous_layout, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "set_window_option", /** @copybrief tmux_cxx::ServerConnection::set_window_option */
            [](ServerConnection &self, std::optional<std::uint64_t> target, std::string name,
               std::string value) {
                unwrap(self.set_window_option(window_option_target(target), std::move(name),
                                              std::move(value)));
            },
            nb::arg("target").none(), nb::arg("name"), nb::arg("value"), docs::set_window_option,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "window_options", /** @copybrief tmux_cxx::ServerConnection::window_options */
            [](ServerConnection &self, std::optional<std::uint64_t> target) {
                return unwrap(self.window_options(window_option_target(target)));
            },
            nb::arg("target").none(), docs::window_options,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "create_window", /** @copybrief tmux_cxx::ServerConnection::create_window */
            [](ServerConnection &self, std::uint64_t session, std::uint32_t index, std::string name,
               std::string command) {
                return unwrap(self.create_window(SessionId{session}, index, std::move(name),
                                                 std::move(command)));
            },
            nb::arg("session"), nb::arg("index"), nb::arg("name"), nb::arg("command") = "/bin/sh",
            docs::create_window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "select_window", /** @copybrief tmux_cxx::ServerConnection::select_window */
            [](ServerConnection &self, std::uint64_t window_link) {
                return unwrap(self.select_window(tmux_cxx::WindowLinkId{window_link}));
            },
            nb::arg("window_link"), docs::select_window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "next_window", /** @copybrief tmux_cxx::ServerConnection::next_window */
            [](ServerConnection &self, std::uint64_t session) {
                return unwrap(self.next_window(SessionId{session}));
            },
            nb::arg("session"), docs::next_window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "previous_window", /** @copybrief tmux_cxx::ServerConnection::previous_window */
            [](ServerConnection &self, std::uint64_t session) {
                return unwrap(self.previous_window(SessionId{session}));
            },
            nb::arg("session"), docs::previous_window, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "split_pane", /** @copybrief tmux_cxx::ServerConnection::split_pane */
            [](ServerConnection &self, std::uint64_t pane, PaneSplitOrientation orientation,
               std::string command, bool zoom_new_pane) {
                return unwrap(
                    self.split_pane(PaneId{pane}, orientation, std::move(command), zoom_new_pane));
            },
            nb::arg("pane"), nb::arg("orientation"), nb::arg("command") = "/bin/sh",
            nb::arg("zoom_new_pane") = false, docs::split_pane,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "resize_pane", /** @copybrief tmux_cxx::ServerConnection::resize_pane */
            [](ServerConnection &self, std::uint64_t pane, PaneResizeDirection direction,
               std::uint32_t cells) {
                return unwrap(self.resize_pane(PaneId{pane}, direction, cells));
            },
            nb::arg("pane"), nb::arg("direction"), nb::arg("cells") = 1, docs::resize_pane,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "resize_pane_to", /** @copybrief tmux_cxx::ServerConnection::resize_pane_to */
            [](ServerConnection &self, std::uint64_t pane, std::optional<std::uint32_t> columns,
               std::optional<std::uint32_t> rows) {
                return unwrap(self.resize_pane_to(PaneId{pane}, columns, rows));
            },
            nb::arg("pane"), nb::arg("columns").none() = nb::none(),
            nb::arg("rows").none() = nb::none(), docs::resize_pane_to,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "select_pane", /** @copybrief tmux_cxx::ServerConnection::select_pane */
            [](ServerConnection &self, std::uint64_t pane, bool preserve_zoom) {
                return unwrap(self.select_pane(PaneId{pane}, preserve_zoom));
            },
            nb::arg("pane"), nb::arg("preserve_zoom") = false, docs::select_pane,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "toggle_pane_zoom", /** @copybrief tmux_cxx::ServerConnection::toggle_pane_zoom */
            [](ServerConnection &self, std::uint64_t pane) {
                return unwrap(self.toggle_pane_zoom(PaneId{pane}));
            },
            nb::arg("pane"), docs::toggle_pane_zoom, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "window_zoom", /** @copybrief tmux_cxx::ServerConnection::window_zoom */
            [](ServerConnection &self, std::uint64_t window) {
                return unwrap(self.window_zoom(tmux_cxx::WindowId{window}));
            },
            nb::arg("window"), docs::window_zoom, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "window_layout", /** @copybrief tmux_cxx::ServerConnection::window_layout */
            [](ServerConnection &self, std::uint64_t window) {
                return unwrap(self.window_layout(tmux_cxx::WindowId{window}));
            },
            nb::arg("window"), docs::window_layout, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "panes", /** @copybrief tmux_cxx::ServerConnection::panes */
            [](ServerConnection &self, std::uint64_t window) {
                return unwrap(self.panes(tmux_cxx::WindowId{window}));
            },
            nb::arg("window"), docs::panes, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "set_paste_buffer", /** @brief Copy arbitrary bytes before releasing the GIL for
                                    server-global storage. */
            [](ServerConnection &self, std::string name, nb::bytes python_bytes) {
                std::string bytes(python_bytes.c_str(), python_bytes.size());
                nb::gil_scoped_release release;
                unwrap(self.set_paste_buffer(std::move(name), std::move(bytes)));
            },
            nb::arg("name"), nb::arg("bytes"), docs::set_paste_buffer)
        .def(
            "add_paste_buffer", /** @brief Copy arbitrary bytes before releasing the GIL for
                                    automatic buffer creation. */
            [](ServerConnection &self, nb::bytes python_bytes) {
                std::string bytes(python_bytes.c_str(), python_bytes.size());
                nb::gil_scoped_release release;
                return unwrap(self.add_paste_buffer(std::move(bytes)));
            },
            nb::arg("bytes"), docs::add_paste_buffer)
        .def(
            "paste_buffers", /** @copybrief tmux_cxx::ServerConnection::paste_buffers */
            [](ServerConnection &self) { return unwrap(self.paste_buffers()); },
            docs::paste_buffers, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "read_paste_buffer", /** @brief Release the GIL for buffer observation and reacquire it
                                     before constructing Python bytes. */
            [](ServerConnection &self, std::string name) {
                std::string bytes;
                {
                    nb::gil_scoped_release release;
                    bytes = unwrap(self.read_paste_buffer(std::move(name)));
                }
                return nb::bytes(bytes.data(), bytes.size());
            },
            nb::arg("name"), docs::read_paste_buffer)
        .def(
            "delete_paste_buffer", /** @copybrief tmux_cxx::ServerConnection::delete_paste_buffer */
            [](ServerConnection &self, std::string name) {
                unwrap(self.delete_paste_buffer(std::move(name)));
            },
            nb::arg("name"), docs::delete_paste_buffer, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "paste_buffer_into_pane",
            /** @copybrief tmux_cxx::ServerConnection::paste_buffer_into_pane */
            [](ServerConnection &self, std::string name, std::uint64_t pane) {
                unwrap(self.paste_buffer_into_pane(std::move(name), PaneId{pane}));
            },
            nb::arg("name"), nb::arg("pane"), docs::paste_buffer_into_pane,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "paste_top_buffer", /** @copybrief tmux_cxx::ServerConnection::paste_top_buffer */
            [](ServerConnection &self, std::uint64_t pane) {
                unwrap(self.paste_top_buffer(PaneId{pane}));
            },
            nb::arg("pane"), docs::paste_top_buffer, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "send_pane_input", /** @brief Copy raw bytes before releasing the GIL to deliver program
                                  input. */
            [](ServerConnection &self, std::uint64_t pane, nb::bytes python_bytes) {
                std::string bytes(python_bytes.c_str(), python_bytes.size());
                nb::gil_scoped_release release;
                unwrap(self.send_pane_input(PaneId{pane}, std::move(bytes)));
            },
            nb::arg("pane"), nb::arg("bytes"), docs::send_pane_input)
        .def(
            "read_pane_output", /** @brief Release the GIL for native observation and reacquire it
                                   before constructing Python bytes. */
            [](ServerConnection &self, std::uint64_t pane) {
                std::string bytes;
                {
                    nb::gil_scoped_release release;
                    bytes = unwrap(self.read_pane_output(PaneId{pane}));
                }
                return nb::bytes(bytes.data(), bytes.size());
            },
            nb::arg("pane"), docs::read_pane_output)
        .def(
            "read_pane_text", /** @copybrief tmux_cxx::ServerConnection::read_pane_text */
            [](ServerConnection &self, std::uint64_t id) {
                return unwrap(self.read_pane_text(PaneId{id}));
            },
            nb::arg("id"), docs::read_pane_text, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "pane_status", /** @copybrief tmux_cxx::ServerConnection::pane_status */
            [](ServerConnection &self, std::uint64_t pane) {
                return unwrap(self.pane_status(PaneId{pane}));
            },
            nb::arg("pane"), docs::pane_status, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "enter_copy_mode", /** @copybrief tmux_cxx::ServerConnection::enter_copy_mode */
            [](ServerConnection &self, std::uint64_t pane) {
                unwrap(self.enter_copy_mode(PaneId{pane}));
            },
            nb::arg("pane"), docs::enter_copy_mode, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "move_copy_cursor", /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor */
            [](ServerConnection &self, std::uint64_t pane, CopyCursorDirection direction,
               std::uint32_t count) {
                unwrap(self.move_copy_cursor(PaneId{pane}, direction, count));
            },
            nb::arg("pane"), nb::arg("direction"), nb::arg("count") = 1, docs::move_copy_cursor,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "move_copy_cursor_to", /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor_to */
            [](ServerConnection &self, std::uint64_t pane, CopyCursorDestination destination) {
                unwrap(self.move_copy_cursor_to(PaneId{pane}, destination));
            },
            nb::arg("pane"), nb::arg("destination"), docs::move_copy_cursor_to,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "scroll_copy_mode", /** @copybrief tmux_cxx::ServerConnection::scroll_copy_mode */
            [](ServerConnection &self, std::uint64_t pane, CopyScrollMotion motion,
               std::uint32_t count) { unwrap(self.scroll_copy_mode(PaneId{pane}, motion, count)); },
            nb::arg("pane"), nb::arg("motion"), nb::arg("count") = 1, docs::scroll_copy_mode,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "begin_copy_selection", /** @copybrief tmux_cxx::ServerConnection::begin_copy_selection
                                     */
            [](ServerConnection &self, std::uint64_t pane) {
                unwrap(self.begin_copy_selection(PaneId{pane}));
            },
            nb::arg("pane"), docs::begin_copy_selection, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "clear_copy_selection", /** @copybrief tmux_cxx::ServerConnection::clear_copy_selection
                                     */
            [](ServerConnection &self, std::uint64_t pane) {
                unwrap(self.clear_copy_selection(PaneId{pane}));
            },
            nb::arg("pane"), docs::clear_copy_selection, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "copy_selection", /** @copybrief tmux_cxx::ServerConnection::copy_selection */
            [](ServerConnection &self, std::uint64_t pane, CopySelectionDisposition disposition) {
                return unwrap(self.copy_selection(PaneId{pane}, disposition));
            },
            nb::arg("pane"), nb::arg("disposition") = CopySelectionDisposition::clear_selection,
            docs::copy_selection, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "cancel_copy_mode", /** @copybrief tmux_cxx::ServerConnection::cancel_copy_mode */
            [](ServerConnection &self, std::uint64_t pane) {
                unwrap(self.cancel_copy_mode(PaneId{pane}));
            },
            nb::arg("pane"), docs::cancel_copy_mode, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "copy_mode", /** @copybrief tmux_cxx::ServerConnection::copy_mode */
            [](ServerConnection &self, std::uint64_t pane) {
                return unwrap(self.copy_mode(PaneId{pane}));
            },
            nb::arg("pane"), docs::copy_mode, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "wait_pane_output", /** @brief Copy the byte pattern, release the GIL while waiting, and
                                   materialize bytes after reacquisition. */
            [](ServerConnection &self, std::uint64_t pane, nb::bytes needle,
               std::uint32_t timeout_ms) {
                std::string pattern(needle.c_str(), needle.size());
                std::string bytes;
                {
                    nb::gil_scoped_release release;
                    bytes =
                        unwrap(self.wait_pane_output(PaneId{pane}, std::move(pattern), timeout_ms));
                }
                return nb::bytes(bytes.data(), bytes.size());
            },
            nb::arg("pane"), nb::arg("needle"), nb::arg("timeout_ms") = 500, docs::wait_pane_output)
        .def(
            "wait_for_signal", /** @copybrief tmux_cxx::ServerConnection::wait_for_signal */
            [](ServerConnection &self, std::string channel, std::uint32_t timeout_ms) {
                unwrap(self.wait_for_signal(std::move(channel), timeout_ms));
            },
            nb::arg("channel"), nb::arg("timeout_ms") = 750, docs::wait_for_signal,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "signal_wait_channel", /** @copybrief tmux_cxx::ServerConnection::signal_wait_channel */
            [](ServerConnection &self, std::string channel) {
                unwrap(self.signal_wait_channel(std::move(channel)));
            },
            nb::arg("channel"), docs::signal_wait_channel, nb::call_guard<nb::gil_scoped_release>())
        .def(
            "lock_wait_channel", /** @copybrief tmux_cxx::ServerConnection::lock_wait_channel */
            [](ServerConnection &self, std::string channel, std::uint32_t timeout_ms) {
                unwrap(self.lock_wait_channel(std::move(channel), timeout_ms));
            },
            nb::arg("channel"), nb::arg("timeout_ms") = 750, docs::lock_wait_channel,
            nb::call_guard<nb::gil_scoped_release>())
        .def(
            "unlock_wait_channel", /** @copybrief tmux_cxx::ServerConnection::unlock_wait_channel */
            [](ServerConnection &self, std::string channel) {
                unwrap(self.unlock_wait_channel(std::move(channel)));
            },
            nb::arg("channel"), docs::unlock_wait_channel, nb::call_guard<nb::gil_scoped_release>())
        .def("close", &ServerConnection::close, docs::close)
        .def(
            "__enter__", /** @brief Borrow this connection for a context without transferring server
                            ownership. */
            [](ServerConnection &self) -> ServerConnection & { return self; },
            nb::rv_policy::reference,
            "Borrow this connection for a context without transferring server ownership.")
        .def(
            "__exit__", /** @brief Close request admission without suppressing the context's
                           exception or destroying sessions. */
            [](ServerConnection &self, const nb::object &, const nb::object &, const nb::object &) {
                self.close();
            },
            nb::arg("exc_type").none(), nb::arg("exc_value").none(), nb::arg("traceback").none(),
            "Close admission without suppressing exceptions or destroying persistent sessions.");
}
