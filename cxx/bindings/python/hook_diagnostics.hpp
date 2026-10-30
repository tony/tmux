#pragma once

#include <nanobind/nanobind.h>

namespace tmux_cxx::python_binding {
/** @brief Register copied hook diagnostics and retain the module's exception type for value access.
 */
void bind_hook_diagnostics(nanobind::module_ &module, nanobind::handle error_type);
} // namespace tmux_cxx::python_binding
