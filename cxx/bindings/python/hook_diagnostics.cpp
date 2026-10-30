#include "hook_diagnostics.hpp"
#include "binding_documentation.hpp"
#include <tmux_cxx/connection/native_request_scope.hpp>
#include <tmux_cxx/hook/hook_diagnostics_snapshot.hpp>

#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>

namespace tmux_cxx::python_binding {
namespace nb = nanobind;
namespace {
/** @brief Copy exact command bytes without interpreting them as Unicode. */
nb::typed<nb::list, nb::bytes> argument_bytes(const std::vector<std::string> &values) {
    nb::list copied;
    for (const auto &value : values)
        copied.append(nb::bytes(value.data(), value.size()));
    return copied;
}
} // namespace

void bind_hook_diagnostics(nb::module_ &module, nb::handle error_type) {
    namespace docs = binding_documentation;
    nb::class_<SessionHookSubject>(module, "SessionHookSubject", docs::session_hook_subject_type)
        .def_prop_ro("id", /** @brief Copy the captured session identity without resolving it. */
                     [](const SessionHookSubject &subject) { return subject.id.value; },
                     docs::session_hook_subject_id)
        .def_ro("name", &SessionHookSubject::name, docs::session_hook_subject_name);
    nb::class_<WindowHookSubject>(module, "WindowHookSubject", docs::window_hook_subject_type)
        .def_prop_ro("id", /** @brief Copy the captured shared-window identity. */
                     [](const WindowHookSubject &subject) { return subject.id.value; },
                     docs::window_hook_subject_id)
        .def_ro("name", &WindowHookSubject::name, docs::window_hook_subject_name);
    nb::class_<PaneHookSubject>(module, "PaneHookSubject", docs::pane_hook_subject_type)
        .def_prop_ro("id", /** @brief Copy the captured pane identity without retaining its program. */
                     [](const PaneHookSubject &subject) { return subject.id.value; },
                     docs::pane_hook_subject_id)
        .def_ro("window", &PaneHookSubject::window, docs::pane_hook_subject_window);
    nb::class_<ExplicitHookSubject>(module, "ExplicitHookSubject", docs::explicit_hook_subject_type);
    nb::class_<HookCommandFlag>(module, "HookCommandFlag", docs::hook_command_flag_type)
        .def_prop_ro("name", /** @brief Copy the ASCII flag spelling as one Unicode character. */
                     [](const HookCommandFlag &flag) { return std::string(1, flag.name); },
                     docs::hook_command_flag_name)
        .def_ro("count", &HookCommandFlag::count, docs::hook_command_flag_count)
        .def_prop_ro("values", /** @brief Preserve each repeated flag value as exact bytes. */
                     [](const HookCommandFlag &flag) { return argument_bytes(flag.values); },
                     docs::hook_command_flag_values);
    nb::class_<CommandHookSnapshot>(module, "CommandHookSnapshot", docs::command_hook_type)
        .def_ro("name", &CommandHookSnapshot::name, docs::command_hook_name)
        .def_ro("flags", &CommandHookSnapshot::flags, docs::command_hook_flags)
        .def_prop_ro("arguments", /** @brief Copy positional argument bytes independently of flags. */
                     [](const CommandHookSnapshot &command) { return argument_bytes(command.arguments); },
                     docs::command_hook_arguments);
    nb::class_<HookTargetSnapshot>(module, "HookTargetSnapshot", docs::hook_target_type)
        .def_prop_ro("session", /** @brief Copy the captured membership's session identity. */
                     [](const HookTargetSnapshot &target) { return target.session.value; },
                     docs::hook_target_session)
        .def_prop_ro("window_link", /** @brief Copy the session-local window membership identity. */
                     [](const HookTargetSnapshot &target) { return target.window_link.value; },
                     docs::hook_target_window_link)
        .def_prop_ro("window", /** @brief Copy the shared-window identity reached by the membership. */
                     [](const HookTargetSnapshot &target) { return target.window.value; },
                     docs::hook_target_window)
        .def_prop_ro("pane", /** @brief Copy the pane selected when the target was captured. */
                     [](const HookTargetSnapshot &target) { return target.pane.value; },
                     docs::hook_target_pane);
    nb::class_<HookDiagnostic>(module, "HookDiagnostic", docs::hook_diagnostic_type)
        .def_ro("hook", &HookDiagnostic::hook, docs::hook_diagnostic_hook)
        .def_ro("scope", &HookDiagnostic::scope, docs::hook_diagnostic_scope)
        .def_ro("subject", &HookDiagnostic::subject, docs::hook_diagnostic_subject)
        .def_ro("target", &HookDiagnostic::target, docs::hook_diagnostic_target)
        .def_prop_ro(
            "error", /** @brief Materialize a failure value without raising it or promising rollback. */
            [type = nb::borrow<nb::object>(error_type)](const HookDiagnostic &diagnostic) {
                auto error = type(diagnostic.error.message);
                error.attr("code") = std::string(tmux_error_code_name(diagnostic.error.code));
                error.attr("operation") = diagnostic.error.operation;
                error.attr("server_instance") = diagnostic.error.server_instance;
                error.attr("effects") = NativeRequestEffects::possible;
                return error;
            },
            nb::sig("def error(self) -> TmuxError"), docs::hook_diagnostic_error);
    nb::class_<HookDiagnosticsSnapshot>(module, "HookDiagnosticsSnapshot", docs::hook_diagnostics_type)
        .def_ro("server_instance", &HookDiagnosticsSnapshot::server_instance,
                docs::hook_diagnostics_server_instance)
        .def_ro("records", &HookDiagnosticsSnapshot::records, docs::hook_diagnostics_records)
        .def_ro("discarded", &HookDiagnosticsSnapshot::discarded, docs::hook_diagnostics_discarded);
}
} // namespace tmux_cxx::python_binding
