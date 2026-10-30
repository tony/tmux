#pragma once

#include <napi.h>
#include <tmux_cxx/hook/hook_diagnostics_snapshot.hpp>

namespace tmux_cxx::node_binding {
/** @brief Copy typed diagnostic values onto the JavaScript thread without native entity handles. */
Napi::Object hook_diagnostics_object(Napi::Env env, const HookDiagnosticsSnapshot &snapshot);
} // namespace tmux_cxx::node_binding
