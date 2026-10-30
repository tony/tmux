cmake_minimum_required(VERSION 4.4)
project(tmux_cxx VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)
include(CheckCXXSourceCompiles)
include(CMakePackageConfigHelpers)

set(TMUX_CXX_STANDARD 23 CACHE STRING "Required native language standard")
if(TMUX_CXX_STANDARD LESS 23)
  message(FATAL_ERROR "tmux-cxx requires C++23 or newer")
endif()
set(TMUX_CXX_STDLIB "libstdc++" CACHE STRING "C++ standard library")
option(TMUX_CXX_SANITIZE "Instrument every native target with ASan and UBSan" OFF)
option(TMUX_CXX_ANALYZE "Run locked clang-tidy before compiling authored C++" OFF)
option(TMUX_CXX_PRECOMPILE_HEADERS "Cache private server, connection, and test headers" OFF)
if(TMUX_CXX_PRECOMPILE_HEADERS)
  # CMake's default compiler prologue suppresses diagnostics in cached project headers.
  set(CMAKE_PCH_PROLOGUE "")
endif()
option(TMUX_CXX_BUILD_PYTHON_BINDING "Build the nanobind Python adapter" ON)
option(TMUX_CXX_BUILD_NODE_BINDING "Build the Node-API JavaScript adapter" ON)
set(TMUX_CXX_NODE_ROOT "${CMAKE_SOURCE_DIR}/_build/tools/node_current" CACHE PATH "Locked Node distribution")
find_package(Python 3.13 REQUIRED COMPONENTS Interpreter)

set(sanitizer_environment)
set(sanitizer_stub_options)
if(TMUX_CXX_SANITIZE)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The binding sanitizer preset requires the declared Linux Clang runtime")
  endif()
  execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=libclang_rt.asan.so
    OUTPUT_VARIABLE sanitizer_runtime OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  if(NOT EXISTS "${sanitizer_runtime}")
    message(FATAL_ERROR "The selected compiler's shared ASan runtime is required")
  endif()
  get_filename_component(sanitizer_runtime_dir "${sanitizer_runtime}" DIRECTORY)
  get_filename_component(sanitizer_llvm_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  set(sanitizer_environment "ASAN_SYMBOLIZER_PATH=${sanitizer_llvm_bin}/llvm-symbolizer"
    "ASAN_OPTIONS=detect_leaks=1:halt_on_error=1"
    "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1")
  set(sanitizer_binding_environment "LD_PRELOAD=${sanitizer_runtime}"
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/support/sanitizers/external_leaks.supp:print_suppressions=1")
  set(sanitizer_stub_options --sanitizer-runtime "${sanitizer_runtime}")
endif()

if(TMUX_CXX_STDLIB STREQUAL "libc++")
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "The libc++ preset requires Clang")
  endif()
  get_filename_component(llvm_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  get_filename_component(llvm_root "${llvm_bin}" DIRECTORY)
  set(llvm_runtime "${llvm_root}/lib/x86_64-unknown-linux-gnu")
  set(CMAKE_REQUIRED_FLAGS "-std=c++23 -stdlib=libc++")
else()
  set(CMAKE_REQUIRED_FLAGS "-std=c++23")
endif()
check_cxx_source_compiles([=[
  #include <expected>
  #include <span>
  #include <utility>
  enum class CheckStatus { success };
  /** @brief Require monadic results, borrowed spans, and typed enum conversions. */
  int main() {
    std::expected<int, int> result(1);
    /** @brief Preserve a successful value through the expected continuation. */
    auto retain = [](int value) { return std::expected<int, int>(value); };
    /** @brief Transform the successful probe value into a zero exit status. */
    auto subtract_one = [](int value) { return value - 1; };
    auto mapped = result.and_then(retain).transform(subtract_one);
    int values[1]{};
    std::span<int> view(values);
    return *mapped + view[0] + std::to_underlying(CheckStatus::success);
  }
]=] TMUX_CXX_REQUIRED_LIBRARY)
if(NOT TMUX_CXX_REQUIRED_LIBRARY)
  message(FATAL_ERROR "Required C++23 std::expected monadic operations, std::span, or std::to_underlying are unavailable")
endif()
check_cxx_source_compiles([=[
  #include <functional>
  /** @brief Require the move-only callable used by native continuations. */
  int main() {
    /** @brief Complete the continuation probe successfully. */
    std::move_only_function<int()> next = [] { return 0; };
    return next();
  }
]=] TMUX_CXX_REQUIRED_CONTINUATION)
if(NOT TMUX_CXX_REQUIRED_CONTINUATION)
  message(FATAL_ERROR "The selected standard library must provide C++23 std::move_only_function")
endif()

# Apply coherent C++23, warning, runtime, instrumentation, and optional analysis settings.
function(tmux_cxx_target target)
  cmake_parse_arguments(settings "SKIP_ANALYSIS" "" "PRECOMPILE_HEADERS" ${ARGN})
  if(settings_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "Unknown native target settings: ${settings_UNPARSED_ARGUMENTS}")
  endif()
  set_target_properties(${target} PROPERTIES CXX_STANDARD ${TMUX_CXX_STANDARD}
    CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO POSITION_INDEPENDENT_CODE YES
    CXX_SCAN_FOR_MODULES OFF)
  if(TMUX_CXX_PRECOMPILE_HEADERS AND settings_PRECOMPILE_HEADERS)
    target_precompile_headers(${target} PRIVATE ${settings_PRECOMPILE_HEADERS})
  endif()
  if(TMUX_CXX_ANALYZE AND NOT settings_SKIP_ANALYSIS)
    set(analyzer "${CMAKE_SOURCE_DIR}/_build/tools/llvm/bin/clang-tidy")
    if(NOT EXISTS "${analyzer}")
      message(FATAL_ERROR "Locked clang-tidy is required; run bootstrap --provision")
    endif()
    set_property(TARGET ${target} PROPERTY CXX_CLANG_TIDY
      "${analyzer};--quiet;--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy;-p;${CMAKE_BINARY_DIR}")
    get_target_property(target_sources ${target} SOURCES)
    if(TMUX_CXX_PRECOMPILE_HEADERS AND settings_PRECOMPILE_HEADERS)
      list(APPEND target_sources
        "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${target}.dir/cmake_pch.hxx.cxx")
    endif()
    foreach(source IN LISTS target_sources)
      if(source MATCHES "\\.(cpp|cxx)$")
        set_property(SOURCE "${source}" APPEND PROPERTY OBJECT_DEPENDS
          "${CMAKE_SOURCE_DIR}/.clang-tidy"
          "${CMAKE_SOURCE_DIR}/support/toolchain.lock.toml"
          "${analyzer}" "${CMAKE_CXX_COMPILER}")
      endif()
    endforeach()
  endif()
  target_compile_features(${target} PUBLIC cxx_std_23)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror=return-type
    -Werror=sign-compare)
  if(TMUX_CXX_STDLIB STREQUAL "libc++")
    target_compile_options(${target} PRIVATE -stdlib=libc++)
    target_link_options(${target} PRIVATE -stdlib=libc++)
    set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "${llvm_runtime}")
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_property(TARGET ${target} PROPERTY LINKER_TYPE LLD)
  endif()
  if(TMUX_CXX_SANITIZE)
    target_compile_options(${target} PRIVATE -O1 -fsanitize=address,undefined,fuzzer-no-link
      -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(${target} PRIVATE -fsanitize=address,undefined -shared-libasan)
    set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "${sanitizer_runtime_dir}")
  endif()
endfunction()

include(cmake/VTerm.cmake)
add_library(tmux_cxx_terminal STATIC src/terminal/terminal_state.cpp
  src/terminal/terminal_key_decoder.cpp src/terminal/scalar_width.cpp)
add_library(tmux_cxx::terminal ALIAS tmux_cxx_terminal)
target_include_directories(tmux_cxx_terminal PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(tmux_cxx_terminal PRIVATE src)
target_include_directories(tmux_cxx_terminal SYSTEM PRIVATE "${vterm_source}/include")
target_link_libraries(tmux_cxx_terminal PRIVATE tmux_cxx::vterm)
set_target_properties(tmux_cxx_terminal PROPERTIES EXPORT_NAME terminal)
tmux_cxx_target(tmux_cxx_terminal)

add_library(tmux_cxx_tmux_protocol STATIC
  src/protocol/tmux/imsg_codec.cpp
  src/protocol/tmux/payload_codec.cpp
  src/protocol/tmux/stock_profile_detector.cpp
  src/protocol/tmux/compatibility_policy.cpp
  src/protocol/tmux/protocol_quirk.cpp
  src/protocol/tmux/stock_client_identification.cpp
  src/protocol/tmux/interactive_client_protocol.cpp
  src/protocol/tmux/stock_command_exchange.cpp)
add_library(tmux_cxx::tmux_protocol ALIAS tmux_cxx_tmux_protocol)
target_include_directories(tmux_cxx_tmux_protocol PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(tmux_cxx_tmux_protocol PRIVATE src)
set_target_properties(tmux_cxx_tmux_protocol PROPERTIES EXPORT_NAME tmux_protocol)
tmux_cxx_target(tmux_cxx_tmux_protocol)

add_library(tmux_cxx_connection STATIC
  src/key_table/key_name.cpp src/key_table/key_table_native_codec.cpp
  src/key_table/operations/bind_key_native_adapter.cpp
  src/key_table/operations/unbind_key_native_adapter.cpp
  src/key_table/operations/remove_key_table_native_adapter.cpp
  src/key_table/operations/read_key_tables_native_adapter.cpp
  src/client/operations/select_client_key_table_native_adapter.cpp
  src/hook/hook_native_codec.cpp
  src/hook/hook_diagnostic_codec.cpp
  src/hook/operations/set_hook_native_adapter.cpp
  src/hook/operations/append_hook_native_adapter.cpp
  src/hook/operations/set_hook_member_native_adapter.cpp
  src/hook/operations/remove_hook_member_native_adapter.cpp
  src/hook/operations/unset_hook_native_adapter.cpp
  src/hook/operations/read_hooks_native_adapter.cpp
  src/hook/operations/read_hook_diagnostics_native_adapter.cpp
  src/server/operations/read_startup_configuration_native_adapter.cpp
  src/protocol/native/framing.cpp src/connection/native_request_transport.cpp
  src/protocol/native/handshake.cpp
  src/protocol/native/reply_envelope.cpp
  src/protocol/native/session_event_codec.cpp
  src/connection/server_connection.cpp src/connection/stock_server_connection.cpp
  src/connection/stock_client_transport.cpp
  src/connection/server_socket_lock.cpp
  src/connection/stock_command_transport.cpp
  src/connection/native_request_scope.cpp
  src/connection/stock_server_operation_catalog.cpp
  src/connection/stock_server_operation_registry.cpp
  src/connection/native_server_channel.cpp
  src/wait_channel/operations/wait_for_signal_connection.cpp
  src/wait_channel/operations/signal_wait_channel_connection.cpp
  src/wait_channel/operations/lock_wait_channel_connection.cpp
  src/wait_channel/operations/unlock_wait_channel_connection.cpp
  src/session/session_event_stream.cpp
  src/session/register_stock_server_operations.cpp
  src/session/operations/create_session_native_adapter.cpp
  src/session/operations/list_sessions_native_adapter.cpp
  src/session/operations/read_session_window_selection_native_adapter.cpp
  src/session/operations/observe_sessions_native_adapter.cpp
  src/session/operations/read_session_events_native_adapter.cpp
  src/session/operations/wait_session_events_native_adapter.cpp
  src/session/operations/list_stock_server_session_names.cpp
  src/session/operations/rename_session_native_adapter.cpp
  src/session/operations/kill_session_native_adapter.cpp
  src/client/operations/list_clients_native_adapter.cpp
  src/client/operations/attach_client_native_adapter.cpp
  src/client/operations/detach_client_native_adapter.cpp
  src/client/operations/resize_client_native_adapter.cpp
  src/client/operations/read_stock_client_compatibility_native_adapter.cpp
  src/window_link/operations/link_window_native_adapter.cpp
  src/window_link/operations/unlink_window_native_adapter.cpp
  src/window_link/operations/list_window_links_native_adapter.cpp
  src/window/operations/read_window_native_adapter.cpp
  src/window/operations/read_window_layout_native_adapter.cpp
  src/window/operations/create_window_native_adapter.cpp
  src/window/operations/rename_window_native_adapter.cpp
  src/window/operations/select_layout_native_adapter.cpp
  src/window/operations/next_layout_native_adapter.cpp
  src/window/operations/previous_layout_native_adapter.cpp
  src/window/operations/read_window_zoom_native_adapter.cpp
  src/window/operations/set_window_option_native_adapter.cpp
  src/window/operations/read_window_options_native_adapter.cpp
  src/window_link/operations/select_window_native_adapter.cpp
  src/window_link/operations/next_window_native_adapter.cpp
  src/window_link/operations/previous_window_native_adapter.cpp
  src/pane/operations/send_pane_input_native_adapter.cpp
  src/pane/operations/read_pane_output_native_adapter.cpp
  src/pane/operations/read_pane_text_native_adapter.cpp
  src/pane/operations/read_pane_status_native_adapter.cpp
  src/pane/operations/wait_pane_output_native_adapter.cpp
  src/pane/operations/split_pane_native_adapter.cpp
  src/pane/operations/resize_pane_native_adapter.cpp
  src/pane/operations/resize_pane_to_native_adapter.cpp
  src/pane/operations/toggle_pane_zoom_native_adapter.cpp
  src/pane/operations/select_pane_native_adapter.cpp
  src/pane/operations/list_panes_native_adapter.cpp
  src/paste_buffer/operations/set_paste_buffer_native_adapter.cpp
  src/paste_buffer/operations/read_paste_buffer_native_adapter.cpp
  src/paste_buffer/operations/delete_paste_buffer_native_adapter.cpp
  src/paste_buffer/operations/paste_buffer_into_pane_native_adapter.cpp
  src/paste_buffer/operations/add_paste_buffer_native_adapter.cpp
  src/paste_buffer/operations/list_paste_buffers_native_adapter.cpp
  src/paste_buffer/operations/paste_top_buffer_native_adapter.cpp
  src/pane/operations/enter_copy_mode_native_adapter.cpp
  src/pane/operations/move_copy_cursor_native_adapter.cpp
  src/pane/operations/move_copy_cursor_to_native_adapter.cpp
  src/pane/operations/scroll_copy_mode_native_adapter.cpp
  src/pane/operations/begin_copy_selection_native_adapter.cpp
  src/pane/operations/clear_copy_selection_native_adapter.cpp
  src/pane/operations/copy_selection_native_adapter.cpp
  src/pane/operations/cancel_copy_mode_native_adapter.cpp
  src/pane/operations/read_copy_mode_native_adapter.cpp
  src/pane/copy_mode_native_codec.cpp
  src/paste_buffer/paste_buffer_native_codec.cpp)
add_library(tmux_cxx::connection ALIAS tmux_cxx_connection)
target_include_directories(tmux_cxx_connection PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(tmux_cxx_connection PRIVATE src)
target_link_libraries(tmux_cxx_connection PRIVATE tmux_cxx_tmux_protocol)
set_target_properties(tmux_cxx_connection PROPERTIES EXPORT_NAME connection)
tmux_cxx_target(tmux_cxx_connection PRECOMPILE_HEADERS <tmux_cxx/connection/server_connection.hpp>)

set(exposure_contract "${CMAKE_BINARY_DIR}/generated/exposure.cpp")
add_custom_command(OUTPUT "${exposure_contract}"
  COMMAND "${Python_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/support/codegen/native_contract.py"
    --output "${exposure_contract}"
  DEPENDS api/exposure.toml support/codegen/exposure.py support/codegen/native_contract.py
  VERBATIM)
add_library(tmux_cxx_exposure OBJECT "${exposure_contract}")
target_include_directories(tmux_cxx_exposure PRIVATE include)
tmux_cxx_target(tmux_cxx_exposure)
target_sources(tmux_cxx_connection PRIVATE $<TARGET_OBJECTS:tmux_cxx_exposure>)

add_library(tmux_cxx_server STATIC
  src/server/api_catalogs.cpp src/server/state.cpp src/server/daemon.cpp
  src/session/operations/read_session_events.cpp
  src/session/operations/wait_session_events.cpp
  src/session/session_event_journal.cpp src/session/session_event_reader.cpp
  src/session/session_activity.cpp src/session/session_selection.cpp
  src/client/client.cpp src/client/client_terminal.cpp src/client/client_terminal_routing.cpp
  src/client/client_key_input.cpp src/client/client_key_queue.cpp
  src/client/client_activity.cpp src/client/attached_client_selection.cpp
  src/client/client_prompt.cpp src/client/prompt_history.cpp
  src/client/client_status.cpp src/client/prompt_edit.cpp
  src/client/operations/open_client_prompt.cpp
  src/client/operations/command_prompt_command.cpp
  src/client/client_status_line.cpp
  src/client/client_command_queue.cpp
  src/client/client_command_output.cpp
  src/client/client_view.cpp src/client/client_view_refresh.cpp src/client/stock_client_lifecycle.cpp
  src/client/register_operations.cpp
  src/client/register_key_bindings.cpp
  src/client/register_commands.cpp src/client/operations/attach_session_command.cpp
  src/client/operations/detach_client_command.cpp
  src/client/operations/request_client_detach.cpp
  src/client/operations/list_clients.cpp src/client/operations/attach_client.cpp
  src/client/operations/detach_client.cpp src/client/operations/resize_client.cpp
  src/client/operations/read_stock_client_compatibility.cpp
  src/protocol/native/operation_catalog.cpp src/protocol/native/operation_registry.cpp
  src/protocol/tmux/accepted_client_protocol.cpp src/protocol/tmux/accepted_client_commands.cpp
  src/protocol/tmux/accepted_client_compatibility.cpp
  src/protocol/tmux/accepted_client_output.cpp
  src/protocol/tmux/client_file_reads.cpp
  src/protocol/tmux/control/channel.cpp
  src/protocol/tmux/control/session_notification_feed.cpp
  src/protocol/tmux/control/selected_session_output_feed.cpp
  src/protocol/tmux/control/command_line.cpp src/protocol/tmux/control/command_result.cpp
  src/protocol/tmux/control/pane_output.cpp src/protocol/tmux/control/session_changed.cpp
  src/protocol/tmux/control/session_renamed.cpp
  src/protocol/tmux/control/sessions_changed.cpp
  src/protocol/native/server_request.cpp
  src/commands/command_context.cpp src/commands/command_catalog.cpp src/commands/command_registry.cpp
  src/commands/command_list.cpp src/commands/command_queue.cpp src/commands/command_text.cpp
  src/configuration/source_file_reader.cpp src/configuration/server_source_files.cpp
  src/configuration/source_file_command.cpp
  src/configuration/startup_configuration.cpp
  src/configuration/server_startup_configuration.cpp src/server/server_command_queue.cpp
  src/server/operations/read_startup_configuration.cpp src/server/register_operations.cpp
  src/wait_channel/wait_channel_store.cpp src/wait_channel/wait_channel_wait.cpp
  src/wait_channel/server_wait_channels.cpp src/wait_channel/native_wait_reply.cpp
  src/wait_channel/register_operations.cpp src/wait_channel/register_commands.cpp
  src/wait_channel/wait_for_command.cpp
  src/wait_channel/operations/wait_for_signal.cpp
  src/wait_channel/operations/signal_wait_channel.cpp
  src/wait_channel/operations/lock_wait_channel.cpp
  src/wait_channel/operations/unlock_wait_channel.cpp
  src/wait_channel/operations/wait_for_signal_native_adapter.cpp
  src/wait_channel/operations/signal_wait_channel_native_adapter.cpp
  src/wait_channel/operations/lock_wait_channel_native_adapter.cpp
  src/wait_channel/operations/unlock_wait_channel_native_adapter.cpp
  src/commands/session_target.cpp
  src/commands/tmux_format.cpp src/commands/format_target.cpp
  src/commands/command_arguments.cpp
  src/commands/format_command_options.cpp
  src/session/format_fields.cpp src/window_link/format_fields.cpp
  src/window/format_fields.cpp src/pane/format_fields.cpp
  src/window_link/operations/list_windows_command.cpp
  src/pane/operations/list_panes_command.cpp
  src/client/operations/display_message_command.cpp
  src/commands/register_option_commands.cpp src/commands/set_option_command.cpp
  src/key_table/key_table.cpp src/key_table/server_key_tables.cpp
  src/key_table/register_operations.cpp src/key_table/register_commands.cpp
  src/key_table/operations/bind_key.cpp src/key_table/operations/unbind_key.cpp
  src/key_table/operations/remove_key_table.cpp src/key_table/operations/read_key_tables.cpp
  src/key_table/operations/bind_key_command.cpp src/key_table/operations/unbind_key_command.cpp
  src/key_table/operations/list_keys_command.cpp
  src/client/operations/select_client_key_table.cpp
  src/client/operations/select_client_key_table_command.cpp
  src/client/client_key_binding.cpp
  src/key_table/single_byte_key_parser.cpp
  src/key_table/default_key_binding_catalog.cpp src/key_table/key_binding_registry.cpp
  src/option/option_catalog.cpp src/option/option_table.cpp
  src/hook/hook_table.cpp
  src/hook/hook_catalog.cpp src/hook/server_hook_tables.cpp
  src/hook/register_operations.cpp
  src/hook/register_commands.cpp src/hook/hook_command_arguments.cpp
  src/commands/command_display.cpp
  src/hook/hook_command_target.cpp
  src/hook/operations/fire_hook.cpp
  src/hook/operations/set_hook_command.cpp src/hook/operations/show_hooks_command.cpp
  src/hook/hook_event.cpp src/hook/hook_invocation.cpp src/hook/format_fields.cpp
  src/hook/hook_diagnostics.cpp src/hook/server_hook_events.cpp
  src/hook/operations/set_hook.cpp src/hook/operations/append_hook.cpp
  src/hook/operations/set_hook_member.cpp src/hook/operations/remove_hook_member.cpp
  src/hook/operations/unset_hook.cpp src/hook/operations/read_hooks.cpp
  src/hook/operations/read_hook_diagnostics.cpp
  src/session/register_operations.cpp
  src/session/operations/read_session_window_selection.cpp
  src/session/register_commands.cpp
  src/session/session_options.cpp
  src/session/operations/create_session_command.cpp src/session/operations/list_sessions_command.cpp
  src/session/operations/rename_session_command.cpp
  src/session/operations/has_session_command.cpp src/session/operations/kill_session_command.cpp
  src/session/operations/create_session.cpp src/session/operations/list_sessions.cpp
  src/session/operations/observe_sessions.cpp
  src/session/operations/rename_session.cpp src/session/operations/kill_session.cpp
  src/session/operations/set_session_option.cpp
  src/pane/register_operations.cpp
  src/pane/register_key_bindings.cpp
  src/pane/register_commands.cpp src/pane/operations/split_window_command.cpp
  src/pane/operations/copy_mode_command_catalog.cpp
  src/pane/operations/copy_mode_command.cpp
  src/pane/operations/send_keys_command.cpp
  src/pane/operations/send_prefix_command.cpp
  src/pane/operations/select_pane_command.cpp src/pane/pane_target.cpp
  src/pane/operations/resize_pane_command.cpp
  src/pane/program.cpp src/pane/pane_output_buffer.cpp src/pane/pane_output_reader.cpp
  src/pane/pane_program_input.cpp src/pane/pty_io.cpp src/pane/pane_exit.cpp src/pane/terminal_resize.cpp
  src/pane/spawn_pane.cpp
  src/pane/terminal_geometry.cpp
  src/pane/pane_screen.cpp
  src/pane/command_output.cpp
  src/pane/pane_copy_mode.cpp
  src/pane/copy_mode.cpp
  src/pane/operations/enter_copy_mode.cpp
  src/pane/operations/move_copy_cursor.cpp
  src/pane/operations/move_copy_cursor_to.cpp
  src/pane/operations/scroll_copy_mode.cpp
  src/pane/operations/begin_copy_selection.cpp
  src/pane/operations/clear_copy_selection.cpp
  src/pane/operations/copy_selection.cpp
  src/pane/operations/cancel_copy_mode.cpp
  src/pane/operations/read_copy_mode.cpp
  src/pane/operations/split_pane.cpp src/pane/operations/select_pane.cpp
  src/pane/operations/resize_pane.cpp
  src/pane/operations/resize_pane_to.cpp
  src/pane/operations/toggle_pane_zoom.cpp
  src/pane/operations/list_panes.cpp
  src/pane/operations/send_pane_input.cpp src/pane/operations/read_pane_output.cpp
  src/pane/operations/read_pane_text.cpp
  src/pane/operations/read_pane_status.cpp
  src/pane/operations/wait_pane_output.cpp
  src/paste_buffer/register_operations.cpp
  src/paste_buffer/register_commands.cpp
  src/paste_buffer/register_key_bindings.cpp
  src/paste_buffer/paste_buffer_store.cpp
  src/paste_buffer/pane_paste.cpp
  src/paste_buffer/operations/set_paste_buffer.cpp
  src/paste_buffer/operations/read_paste_buffer.cpp
  src/paste_buffer/operations/delete_paste_buffer.cpp
  src/paste_buffer/operations/paste_buffer_into_pane.cpp
  src/paste_buffer/operations/add_paste_buffer.cpp
  src/paste_buffer/operations/list_paste_buffers.cpp
  src/paste_buffer/operations/paste_top_buffer.cpp
  src/paste_buffer/operations/set_buffer_command.cpp
  src/paste_buffer/operations/delete_buffer_command.cpp
  src/paste_buffer/operations/paste_buffer_command.cpp
  src/window/register_operations.cpp
  src/window/layout.cpp src/window/layout_presets.cpp src/window/window_size.cpp
  src/window/window_geometry.cpp src/window/operations/read_window_zoom.cpp
  src/window/window_name.cpp
  src/window/operations/read_window.cpp
  src/window/operations/read_window_layout.cpp
  src/window/window_options.cpp
  src/window/operations/set_window_option.cpp src/window/operations/read_window_options.cpp
  src/window/operations/set_window_option_command.cpp
  src/window/operations/create_window.cpp
  src/window/operations/rename_window.cpp src/window/operations/rename_window_command.cpp
  src/window/operations/select_layout.cpp src/window/operations/select_layout_command.cpp
  src/window/operations/next_layout.cpp src/window/operations/next_layout_command.cpp
  src/window/operations/previous_layout.cpp src/window/operations/previous_layout_command.cpp
  src/window/register_key_bindings.cpp
  src/window/register_commands.cpp src/window/operations/new_window_command.cpp
  src/window_link/register_operations.cpp
  src/window_link/register_commands.cpp src/window_link/window_target.cpp
  src/window_link/register_key_bindings.cpp
  src/window_link/operations/select_window.cpp src/window_link/operations/select_window_command.cpp
  src/window_link/operations/next_window.cpp src/window_link/operations/next_window_command.cpp
  src/window_link/operations/previous_window.cpp src/window_link/operations/previous_window_command.cpp
  src/window_link/operations/link_window.cpp src/window_link/operations/unlink_window.cpp
  src/window_link/operations/list_window_links.cpp)
add_library(tmux_cxx::server ALIAS tmux_cxx_server)
target_link_libraries(tmux_cxx_server PUBLIC tmux_cxx_connection
  PRIVATE tmux_cxx_terminal tmux_cxx_tmux_protocol util)
target_include_directories(tmux_cxx_server PRIVATE src)
set_target_properties(tmux_cxx_server PROPERTIES EXPORT_NAME server)
tmux_cxx_target(tmux_cxx_server PRECOMPILE_HEADERS <tmux_cxx/server/server.hpp>)

find_path(TMUX_CXX_TERMINFO_INCLUDE_DIR term.h REQUIRED)
find_library(TMUX_CXX_TERMINFO_LIBRARY NAMES tinfo REQUIRED)
add_library(tmux_cxx_cli STATIC src/cli/action_registry.cpp src/cli/action_catalog.cpp
  src/cli/client_options.cpp
  src/client/client_process.cpp src/client/terminfo.cpp
  src/client/command_process.cpp
  src/client/server_endpoint.cpp src/client/server_startup.cpp
  src/client/register_cli_actions.cpp
  src/client/operations/attach_session_cli_action.cpp
  src/session/register_cli_actions.cpp
  src/session/operations/new_session_cli_action.cpp
  src/session/operations/create_session_cli_action.cpp
  src/session/operations/list_sessions_cli_action.cpp)
target_link_libraries(tmux_cxx_cli PRIVATE tmux_cxx_connection "${TMUX_CXX_TERMINFO_LIBRARY}")
target_include_directories(tmux_cxx_cli PRIVATE src)
target_include_directories(tmux_cxx_cli SYSTEM PRIVATE "${TMUX_CXX_TERMINFO_INCLUDE_DIR}")
tmux_cxx_target(tmux_cxx_cli)

add_executable(tmux-cxx src/main.cpp)
target_include_directories(tmux-cxx PRIVATE src)
target_link_libraries(tmux-cxx PRIVATE tmux_cxx_server tmux_cxx_cli)
tmux_cxx_target(tmux-cxx)

if(TMUX_CXX_BUILD_PYTHON_BINDING)
  set(binding_documentation "${CMAKE_BINARY_DIR}/generated/binding_documentation.hpp")
  add_custom_command(OUTPUT "${binding_documentation}"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/support/codegen/binding_documentation.py"
      --output "${binding_documentation}"
    DEPENDS api/exposure.toml support/codegen/exposure.py
      support/codegen/binding_documentation.py
      include/tmux_cxx/connection/server_connection.hpp
      include/tmux_cxx/connection/native_request_scope.hpp
      include/tmux_cxx/client/client_snapshot.hpp
      include/tmux_cxx/server/startup_configuration_snapshot.hpp
      include/tmux_cxx/hook/hook_owner.hpp
      include/tmux_cxx/hook/hook_table_snapshot.hpp
      include/tmux_cxx/key_table/key_tables_snapshot.hpp
      include/tmux_cxx/commands/command_snapshot.hpp
      include/tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp
      include/tmux_cxx/session/session_event_stream.hpp
      include/tmux_cxx/session/session_snapshot.hpp
      include/tmux_cxx/session/session_window_selection_snapshot.hpp
      include/tmux_cxx/window/window_snapshot.hpp
      include/tmux_cxx/window/window_layout_snapshot.hpp
      include/tmux_cxx/window/window_zoom_snapshot.hpp
      include/tmux_cxx/window_link/window_link_snapshot.hpp
      include/tmux_cxx/pane/pane_snapshot.hpp
      include/tmux_cxx/pane/pane_status_snapshot.hpp
      include/tmux_cxx/pane/pane_text_snapshot.hpp
      include/tmux_cxx/pane/copy_mode_snapshot.hpp
      include/tmux_cxx/pane/copy_mode_source.hpp
      include/tmux_cxx/pane/copy_position.hpp
      include/tmux_cxx/pane/copy_cursor_direction.hpp
      include/tmux_cxx/pane/copy_cursor_destination.hpp
      include/tmux_cxx/pane/copy_scroll_motion.hpp
      include/tmux_cxx/pane/copy_selection_disposition.hpp
      include/tmux_cxx/paste_buffer/paste_buffer_snapshot.hpp
      include/tmux_cxx/window/window_options_snapshot.hpp
      include/tmux_cxx/window/mode_keys.hpp
      include/tmux_cxx/wait_channel/wait_channel_wait.hpp
    VERBATIM)
  add_custom_target(binding_documentation_header ALL DEPENDS "${binding_documentation}")
endif()

if(TMUX_CXX_BUILD_NODE_BINDING)
  set(node_contracts "${CMAKE_BINARY_DIR}/generated/node_operation_contracts.hpp")
  add_custom_command(OUTPUT "${CMAKE_SOURCE_DIR}/bindings/node/index.d.ts" "${node_contracts}"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/support/codegen/node/generate.py"
      --contracts-output "${node_contracts}"
    DEPENDS api/exposure.toml support/codegen/exposure.py support/codegen/node/generate.py
      include/tmux_cxx/connection/server_connection.hpp
      include/tmux_cxx/client/client_snapshot.hpp
      include/tmux_cxx/server/startup_configuration_snapshot.hpp
      include/tmux_cxx/hook/hook_owner.hpp
      include/tmux_cxx/hook/hook_table_snapshot.hpp
      include/tmux_cxx/key_table/key_tables_snapshot.hpp
      include/tmux_cxx/commands/command_snapshot.hpp
      include/tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp
      include/tmux_cxx/session/session_event_stream.hpp
      include/tmux_cxx/session/session_snapshot.hpp
      include/tmux_cxx/session/session_window_selection_snapshot.hpp
      include/tmux_cxx/window/window_snapshot.hpp
      include/tmux_cxx/window/window_layout_snapshot.hpp
      include/tmux_cxx/window/window_zoom_snapshot.hpp
      include/tmux_cxx/window_link/window_link_snapshot.hpp
      include/tmux_cxx/pane/pane_snapshot.hpp
      include/tmux_cxx/pane/pane_status_snapshot.hpp
      include/tmux_cxx/pane/pane_text_snapshot.hpp
      include/tmux_cxx/pane/copy_mode_snapshot.hpp
      include/tmux_cxx/pane/copy_mode_source.hpp
      include/tmux_cxx/pane/copy_position.hpp
      include/tmux_cxx/pane/copy_cursor_direction.hpp
      include/tmux_cxx/pane/copy_cursor_destination.hpp
      include/tmux_cxx/pane/copy_scroll_motion.hpp
      include/tmux_cxx/pane/copy_selection_disposition.hpp
      include/tmux_cxx/paste_buffer/paste_buffer_snapshot.hpp
      include/tmux_cxx/window/window_options_snapshot.hpp
      include/tmux_cxx/window/mode_keys.hpp
    VERBATIM)
  add_custom_target(node_declarations ALL
    DEPENDS "${CMAKE_SOURCE_DIR}/bindings/node/index.d.ts" "${node_contracts}")
endif()

if(TMUX_CXX_BUILD_PYTHON_BINDING)
  find_package(Python 3.13 REQUIRED COMPONENTS Interpreter Development.Module)
  execute_process(COMMAND "${Python_EXECUTABLE}" -m nanobind --cmake_dir
    OUTPUT_VARIABLE nanobind_dir OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  find_package(nanobind CONFIG REQUIRED PATHS "${nanobind_dir}" NO_DEFAULT_PATH)
  nanobind_add_module(_native NOMINSIZE NOSTRIP bindings/python/module.cpp
    bindings/python/hook_diagnostics.cpp)
  target_link_libraries(_native PRIVATE tmux_cxx_connection)
  tmux_cxx_target(_native)
  # Nanobind's runtime must use the same standard library as the extension.
  if(TMUX_CXX_STDLIB STREQUAL "libc++")
    target_compile_options(nanobind-static PRIVATE -stdlib=libc++)
  endif()
  if(TMUX_CXX_SANITIZE)
    target_compile_options(nanobind-static PRIVATE -O1 -fsanitize=address,undefined,fuzzer-no-link
      -fno-sanitize-recover=all -fno-omit-frame-pointer)
  endif()
  set(python_dir "${CMAKE_BINARY_DIR}/python/tmux_cxx")
  file(MAKE_DIRECTORY "${python_dir}")
  foreach(python_module IN ITEMS __init__.py server_connection.py session_event_stream.py
      async_request_scheduler.py async_server_connection.py)
    configure_file("bindings/python/tmux_cxx/${python_module}" "${python_dir}/${python_module}"
      COPYONLY)
  endforeach()
  set_target_properties(_native PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${python_dir}")
  file(WRITE "${python_dir}/py.typed" "")
  add_custom_command(OUTPUT "${python_dir}/_native.pyi"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/support/codegen/python/generate.py"
      --python-path "${CMAKE_BINARY_DIR}/python" --output "${python_dir}/_native.pyi"
      ${sanitizer_stub_options}
    DEPENDS _native api/exposure.toml support/codegen/exposure.py support/codegen/python/generate.py
    VERBATIM)
  add_custom_target(python_stubs ALL DEPENDS "${python_dir}/_native.pyi")
  add_custom_command(OUTPUT "${python_dir}/async_server_connection.py"
    COMMAND "${Python_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/support/codegen/python/generate_async.py"
      --native-stub "${python_dir}/_native.pyi"
      --output "${python_dir}/async_server_connection.py"
    DEPENDS "${python_dir}/_native.pyi" api/exposure.toml support/codegen/exposure.py
      support/codegen/python/generate_async.py
      include/tmux_cxx/connection/server_connection.hpp
    VERBATIM)
  add_custom_target(python_async_operations ALL
    DEPENDS "${python_dir}/async_server_connection.py")

  add_dependencies(_native binding_documentation_header)
  target_include_directories(_native PRIVATE "${CMAKE_BINARY_DIR}/generated")

  install(TARGETS _native LIBRARY DESTINATION tmux_cxx)
  install(FILES "${python_dir}/_native.pyi" "${python_dir}/py.typed" DESTINATION tmux_cxx)
endif()

if(TMUX_CXX_BUILD_NODE_BINDING)
  set(node_headers "${TMUX_CXX_NODE_ROOT}/include/node")
  set(node_api_headers "${CMAKE_SOURCE_DIR}/bindings/node/node_modules/node-addon-api")
  if(NOT EXISTS "${node_headers}/node_api.h" OR NOT EXISTS "${node_api_headers}/napi.h")
    message(FATAL_ERROR "Node and node-addon-api are required; run the documented bootstrap")
  endif()
  add_library(tmux_cxx_node MODULE bindings/node/addon.cpp
    bindings/node/hook_diagnostics.cpp
    bindings/node/node_request_scheduler.cpp bindings/node/node_connection_state.cpp
    bindings/node/node_request_delivery.cpp)
  target_include_directories(tmux_cxx_node SYSTEM PRIVATE "${node_headers}" "${node_api_headers}")
  target_include_directories(tmux_cxx_node PRIVATE "${CMAKE_BINARY_DIR}/generated")
  target_compile_definitions(tmux_cxx_node PRIVATE NAPI_VERSION=10
    NODE_ADDON_API_CPP_EXCEPTIONS NODE_ADDON_API_CPP_EXCEPTIONS_ALL)
  target_link_libraries(tmux_cxx_node PRIVATE tmux_cxx_connection)
  tmux_cxx_target(tmux_cxx_node)
  add_dependencies(tmux_cxx_node node_declarations)
  set_target_properties(tmux_cxx_node PROPERTIES PREFIX "" SUFFIX ".node"
    OUTPUT_NAME tmux_cxx LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/node")
endif()

if(BUILD_TESTING)
  file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test_tmp")
  if(NOT EXISTS "${CMAKE_SOURCE_DIR}/_build/tools/googletest/CMakeLists.txt")
    message(FATAL_ERROR "Locked GoogleTest sources are required; run bootstrap --provision")
  endif()
  set(INSTALL_GTEST OFF CACHE BOOL "Keep test dependencies out of installed products" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "Use a single native test framework" FORCE)
  add_subdirectory(_build/tools/googletest _build/googletest EXCLUDE_FROM_ALL)
  tmux_cxx_target(gtest SKIP_ANALYSIS)
  tmux_cxx_target(gtest_main SKIP_ANALYSIS)
  include(GoogleTest)
  add_executable(server_test tests/cpp/server_test.cpp tests/cpp/operation_registry_test.cpp
    tests/cpp/command_queue_test.cpp tests/cpp/command_callback_test.cpp
    tests/cpp/wait_channel_test.cpp
    tests/cpp/hook_commands_test.cpp tests/cpp/command_after_hook_test.cpp
    tests/cpp/command_file_test.cpp
    tests/cpp/source_file_reader_test.cpp tests/cpp/client_file_reads_test.cpp
    tests/cpp/startup_configuration_test.cpp
    tests/cpp/command_target_test.cpp tests/cpp/command_queue_target_test.cpp
    tests/cpp/pane_command_target_test.cpp tests/cpp/command_client_context_test.cpp
    tests/cpp/send_prefix_command_test.cpp
    tests/cpp/detach_client_command_test.cpp
    tests/cpp/support/control_client.cpp
    tests/cpp/support/pane_output.cpp
    tests/cpp/window_layout_test.cpp
    tests/cpp/window_layout_cycle_test.cpp
    tests/cpp/window_zoom_test.cpp
    tests/cpp/window_zoom_commands_test.cpp
    tests/cpp/native_request_capabilities_test.cpp
    tests/cpp/native_request_scope_test.cpp
    tests/cpp/window_layout_commands_test.cpp
    tests/cpp/command_registry_test.cpp tests/cpp/control_command_line_test.cpp
    tests/cpp/session_target_test.cpp tests/cpp/session_defaults_test.cpp
    tests/cpp/window_defaults_test.cpp tests/cpp/window_name_test.cpp
    tests/cpp/session_window_selection_test.cpp
    tests/cpp/read_layout_status_test.cpp
    tests/cpp/pane_exit_test.cpp
    tests/cpp/pane_exit_descendant_test.cpp
    tests/cpp/tmux_format_test.cpp
    tests/cpp/session_commands_test.cpp
    tests/cpp/control_channel_test.cpp
    tests/cpp/key_table_test.cpp
    tests/cpp/default_key_bindings_test.cpp
    tests/cpp/runtime_key_tables_test.cpp tests/cpp/runtime_key_routing_test.cpp
    tests/cpp/key_name_test.cpp tests/cpp/key_table_native_test.cpp
    tests/cpp/key_table_commands_test.cpp
    tests/cpp/terminal_key_decoder_test.cpp
    tests/cpp/copy_mode_test.cpp
    tests/cpp/pane_copy_mode_test.cpp
    tests/cpp/pane_copy_resize_test.cpp
    tests/cpp/pane_absolute_resize_test.cpp
    tests/cpp/pane_absolute_resize_commands_test.cpp
    tests/cpp/copy_mode_commands_test.cpp
    tests/cpp/option_test.cpp
    tests/cpp/hook_table_test.cpp
    tests/cpp/hook_catalog_test.cpp tests/cpp/hook_ownership_test.cpp
    tests/cpp/hook_event_test.cpp
    tests/cpp/hook_operations_test.cpp
    tests/cpp/hook_native_test.cpp
    tests/cpp/stock_server_operation_catalog_test.cpp
    tests/cpp/cli_action_registry_test.cpp
    tests/cpp/native_protocol_test.cpp
    tests/cpp/tmux_protocol_test.cpp
    tests/cpp/terminal_state_test.cpp tests/cpp/terminal_history_test.cpp
    tests/cpp/pane_program_input_test.cpp
    tests/cpp/pane_program_test.cpp tests/cpp/pane_pty_io_test.cpp tests/cpp/client_test.cpp
    tests/cpp/client_prompt_test.cpp
    tests/cpp/prompt_client_selection_test.cpp
    tests/cpp/command_prompt_test.cpp tests/cpp/window_key_commands_test.cpp
    tests/cpp/client_command_output_test.cpp
    tests/cpp/client_key_queue_test.cpp
    tests/cpp/prompt_edit_test.cpp
    tests/cpp/paste_buffer_test.cpp)
  target_sources(server_test PRIVATE tests/cpp/interactive_client_protocol_test.cpp
    tests/cpp/stock_client_transport_test.cpp tests/cpp/server_startup_test.cpp)
  target_link_libraries(server_test PRIVATE tmux_cxx_server tmux_cxx_cli GTest::gtest_main)
  set_property(SOURCE tests/cpp/source_file_reader_test.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS TMUX_CXX_TEST_DAEMON="$<TARGET_FILE:tmux-cxx>")
  set_property(SOURCE tests/cpp/pane_exit_descendant_test.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS TMUX_CXX_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}/test_tmp")
  # Source-reader tests execute the daemon; their compilation only needs its path.
  set_property(TARGET server_test APPEND PROPERTY LINK_DEPENDS "$<TARGET_FILE:tmux-cxx>")
  target_include_directories(server_test PRIVATE src)
  tmux_cxx_target(server_test PRECOMPILE_HEADERS <gtest/gtest.h> <tmux_cxx/server/server.hpp>)
  add_executable(sanitizer_probe tests/cpp/sanitizer_probe.cpp)
  tmux_cxx_target(sanitizer_probe SKIP_ANALYSIS)
  add_executable(stock_server_client_test tests/cpp/stock_server_client_test.cpp)
  target_link_libraries(stock_server_client_test PRIVATE tmux_cxx_connection)
  tmux_cxx_target(stock_server_client_test)
  foreach(fuzz_component native_protocol tmux_protocol terminal_state tmux_format)
    set(fuzz_input "${fuzz_component}_fuzz_input")
    add_library(${fuzz_input} OBJECT "tests/cpp/fuzz/${fuzz_component}.cpp")
    target_include_directories(${fuzz_input} PRIVATE src include)
    tmux_cxx_target(${fuzz_input})
    if(TMUX_CXX_SANITIZE)
      set(fuzz_driver "${fuzz_component}_fuzz")
      add_executable(${fuzz_driver} $<TARGET_OBJECTS:${fuzz_input}>)
      target_link_libraries(${fuzz_driver} PRIVATE tmux_cxx_server)
      tmux_cxx_target(${fuzz_driver})
      target_link_options(${fuzz_driver} PRIVATE -fsanitize=fuzzer)
    endif()
  endforeach()
  gtest_discover_tests(server_test DISCOVERY_MODE PRE_TEST
    PROPERTIES TIMEOUT 1 LABELS "inner" ENVIRONMENT "${sanitizer_environment}")
  if(TMUX_CXX_BUILD_PYTHON_BINDING AND TMUX_CXX_BUILD_NODE_BINDING)
    set(test_environment "PYTHONPATH=${CMAKE_BINARY_DIR}/python"
      "TMUX_CXX_DAEMON=$<TARGET_FILE:tmux-cxx>"
      "TMUX_CXX_STOCK_CLIENT=${CMAKE_SOURCE_DIR}/_build/fixtures/tmux-3.4/bin/tmux"
      "TMUX_CXX_MODERN_STOCK_CLIENT=${CMAKE_SOURCE_DIR}/_build/fixtures/tmux-3.7/bin/tmux"
      "TMUX_CXX_STOCK_SERVER_CLIENT=$<TARGET_FILE:stock_server_client_test>"
      "TMUX_CXX_ADDON=$<TARGET_FILE:tmux_cxx_node>"
      "TMPDIR=${CMAKE_BINARY_DIR}/test_tmp" ${sanitizer_environment} ${sanitizer_binding_environment})
    add_test(NAME python-server COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-server"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_server.py"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_hooks.py"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_key_tables.py")
    add_test(NAME python-shared-server COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-shared"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_shared_server.py")
    add_test(NAME python-session-events COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-sevent" -m "not slow"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_session_events.py")
    add_test(NAME python-session-retention-gap COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-sgap"
      "${CMAKE_SOURCE_DIR}/tests/integration/test_session_events.py::test_session_event_stream_recovers_after_retention_gap")
    set_tests_properties(python-session-retention-gap PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-native-protocol COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-native"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_native_replies.py")
    add_test(NAME python-async-server COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-async"
      -m "not slow" "${CMAKE_SOURCE_DIR}/tests/integration/test_async_server.py")
    add_test(NAME python-async-native-requests COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-arpc"
      -m "not slow" "${CMAKE_SOURCE_DIR}/tests/compat/test_async_native_requests.py")
    add_test(NAME python-stock-compatibility COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-stock"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_clients.py")
    add_test(NAME python-cpp-terminal-client COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-cclient"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_cpp_terminal_client.py")
    add_test(NAME python-client-prompt COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-prompt"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_client_prompt.py")
    add_test(NAME python-cpp-server-startup COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-cstart"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_cpp_server_startup.py")
    add_test(NAME python-stock-commands COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-command"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_commands.py")
    add_test(NAME python-pane-target-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-pane-target"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_pane_command_targets.py")
    set_tests_properties(python-pane-target-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-send-prefix-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-prefix"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_send_prefix.py")
    set_tests_properties(python-send-prefix-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-detach-client-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-detach"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_detach_client.py")
    set_tests_properties(python-detach-client-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-stock-reads COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-reads"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_reads.py")
    add_test(NAME python-stock-command-queues COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-queues"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_command_queues.py")
    add_test(NAME python-stock-key-tables COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-keys" -m "not slow"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_key_table_commands.py")
    add_test(NAME python-stock-key-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-key-reference" -m slow
      "${CMAKE_SOURCE_DIR}/tests/compat/test_key_table_commands.py")
    set_tests_properties(python-stock-key-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-stock-hooks COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-hooks" -m "not slow"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_hook_commands.py")
    # Partition real hook comparisons by stock release within each five-second deadline.
    function(tmux_cxx_add_hook_reference_test name selection)
      add_test(NAME "python-hook-reference-${name}" COMMAND "${Python_EXECUTABLE}" -m pytest -q
        --basetemp "${CMAKE_BINARY_DIR}/test_tmp/ph-${name}" -m slow -k "${selection}"
        "${CMAKE_SOURCE_DIR}/tests/compat/test_hook_commands.py")
      set_tests_properties("python-hook-reference-${name}" PROPERTIES
        ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endfunction()
    tmux_cxx_add_hook_reference_test(legacy "not TMUX_CXX_MODERN_STOCK_CLIENT")
    tmux_cxx_add_hook_reference_test(modern "TMUX_CXX_MODERN_STOCK_CLIENT")
    add_test(NAME python-stock-source-files COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-source"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_source_files.py")
    add_test(NAME python-startup-configuration COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-startup"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_startup_configuration.py")
    add_test(NAME python-stock-session-lifecycle COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-life" -m "not slow"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_session_lifecycle.py")
    add_test(NAME python-stock-session-targets COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-starg" -m "slow"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_session_lifecycle.py")
    set_tests_properties(python-stock-session-targets PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-stock-copy-mode COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-copy"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_copy_mode.py")
    add_test(NAME python-copy-mode-clients COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pc-attach"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_copy_mode_clients.py")
    add_test(NAME python-layout-cycle-clients COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pl-cycle"
      -m "not slow" "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_layout_cycles.py")
    add_test(NAME python-layout-cycle-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pl-cref"
      -m slow "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_layout_cycles.py")
    set_tests_properties(python-layout-cycle-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-pane-absolute-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pa-ref"
      "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_absolute_resize.py")
    set_tests_properties(python-pane-absolute-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    add_test(NAME python-pane-zoom-clients COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pz-client"
      -m "not slow" "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_zoom.py")
    add_test(NAME python-pane-zoom-reference COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pz-ref"
      -m slow "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_zoom.py")
    set_tests_properties(python-pane-zoom-reference PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    # Layout reference matrices retain five-second bounds outside the mid loop.
    function(tmux_cxx_add_layout_reference_test name case)
      add_test(NAME "python-layout-${name}" COMMAND "${Python_EXECUTABLE}" -m pytest -q
        --basetemp "${CMAKE_BINARY_DIR}/test_tmp/pl-${name}"
        "${CMAKE_SOURCE_DIR}/tests/compat/test_stock_layouts.py::${case}")
      set_tests_properties("python-layout-${name}" PROPERTIES
        ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "outer"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endfunction()
    tmux_cxx_add_layout_reference_test(legacy
      "test_named_layouts_follow_modern_geometry_through_stock_clients[TMUX_CXX_STOCK_CLIENT]")
    tmux_cxx_add_layout_reference_test(modern
      "test_named_layouts_follow_modern_geometry_through_stock_clients[TMUX_CXX_MODERN_STOCK_CLIENT]")
    tmux_cxx_add_layout_reference_test(residual
      test_tmux_34_layout_remainders_are_an_explicit_compatibility_limit)
    tmux_cxx_add_layout_reference_test(border test_pane_border_resizing_matches_stock_layouts)
    add_test(NAME python-tooling COMMAND "${Python_EXECUTABLE}" -m pytest -q
      --basetemp "${CMAKE_BINARY_DIR}/test_tmp/py-tooling"
      "${CMAKE_SOURCE_DIR}/tests/tooling/test_bootstrap.py"
      "${CMAKE_SOURCE_DIR}/tests/tooling/test_codegen.py"
      "${CMAKE_SOURCE_DIR}/tests/tooling/test_check.py")
    add_test(NAME node-server COMMAND "${TMUX_CXX_NODE_ROOT}/bin/node"
      "${CMAKE_SOURCE_DIR}/bindings/node/node_modules/vitest/vitest.mjs" run
      --root "${CMAKE_SOURCE_DIR}/bindings/node")
    add_test(NAME node-server-lts COMMAND "${CMAKE_SOURCE_DIR}/_build/tools/node_lts/bin/node"
      "${CMAKE_SOURCE_DIR}/bindings/node/node_modules/vitest/vitest.mjs" run
      --root "${CMAKE_SOURCE_DIR}/bindings/node")
    set_tests_properties(python-server python-shared-server python-session-events
      python-native-protocol python-stock-compatibility python-cpp-terminal-client python-client-prompt
      python-cpp-server-startup
      python-async-server python-async-native-requests
      python-stock-commands python-stock-reads python-stock-command-queues python-stock-source-files
      python-stock-hooks
      python-stock-key-tables
      python-startup-configuration
      python-stock-session-lifecycle python-stock-copy-mode
      python-layout-cycle-clients python-pane-zoom-clients
      python-copy-mode-clients python-tooling
      node-server node-server-lts PROPERTIES
      ENVIRONMENT "${test_environment}" TIMEOUT 5 LABELS "mid"
      WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
  endif()
endif()

install(TARGETS tmux_cxx_connection tmux_cxx_server tmux_cxx_terminal tmux_cxx_tmux_protocol tmux-cxx
  EXPORT tmux_cxxTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${vterm_archive}" DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES "${vterm_source}/LICENSE" DESTINATION ${CMAKE_INSTALL_DATADIR}/tmux-cxx/licenses
  RENAME libvterm.txt)
install(FILES third_party/licenses/tmux_window_name.txt
  DESTINATION ${CMAKE_INSTALL_DATADIR}/tmux-cxx/licenses RENAME tmux_window_name.txt)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT tmux_cxxTargets NAMESPACE tmux_cxx:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tmux_cxx)
configure_package_config_file(cmake/tmux_cxxConfig.cmake.in
  "${CMAKE_BINARY_DIR}/tmux_cxxConfig.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tmux_cxx)
write_basic_package_version_file("${CMAKE_BINARY_DIR}/tmux_cxxConfigVersion.cmake"
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_BINARY_DIR}/tmux_cxxConfig.cmake"
  "${CMAKE_BINARY_DIR}/tmux_cxxConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/tmux_cxx)
