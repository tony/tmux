#include "hook_diagnostics.hpp"

namespace tmux_cxx::node_binding {
namespace {
/** @brief Copy command argument bytes without converting them through JavaScript strings. */
Napi::Array argument_buffers(Napi::Env env, const std::vector<std::string> &values) {
    auto array = Napi::Array::New(env, values.size());
    for (std::size_t index = 0; index < values.size(); ++index)
        array.Set(static_cast<std::uint32_t>(index),
                  Napi::Buffer<char>::Copy(env, values[index].data(), values[index].size()));
    return array;
}

/** @brief Copy a shared window's event-time identity and name. */
Napi::Object window_subject_object(Napi::Env env, const WindowHookSubject &subject) {
    auto object = Napi::Object::New(env);
    object.Set("id", Napi::BigInt::New(env, subject.id.value));
    object.Set("name", subject.name);
    return object;
}

/** @brief Preserve the closed trigger alternative and its copied facts. */
Napi::Object hook_subject_object(Napi::Env env, const HookSubjectSnapshot &subject) {
    return std::visit(
        /** @brief Project only the fields belonging to this trigger's discriminated type. */
        [&](const auto &value) {
            using Subject = std::decay_t<decltype(value)>;
            auto object = Napi::Object::New(env);
            if constexpr (std::same_as<Subject, SessionHookSubject>) {
                object.Set("kind", "session");
                object.Set("id", Napi::BigInt::New(env, value.id.value));
                object.Set("name", value.name);
            } else if constexpr (std::same_as<Subject, WindowHookSubject>) {
                object = window_subject_object(env, value);
                object.Set("kind", "window");
            } else if constexpr (std::same_as<Subject, PaneHookSubject>) {
                object.Set("kind", "pane");
                object.Set("id", Napi::BigInt::New(env, value.id.value));
                object.Set("window", window_subject_object(env, value.window));
            } else if constexpr (std::same_as<Subject, CommandHookSnapshot>) {
                object.Set("kind", "command");
                object.Set("name", value.name);
                auto flags = Napi::Array::New(env, value.flags.size());
                for (std::size_t index = 0; index < value.flags.size(); ++index) {
                    const auto &flag = value.flags[index];
                    auto copied = Napi::Object::New(env);
                    copied.Set("name", std::string(1, flag.name));
                    copied.Set("count", flag.count);
                    copied.Set("values", argument_buffers(env, flag.values));
                    flags.Set(static_cast<std::uint32_t>(index), copied);
                }
                object.Set("flags", flags);
                object.Set("arguments", argument_buffers(env, value.arguments));
            } else {
                object.Set("kind", "explicit");
            }
            return object;
        },
        subject);
}
} // namespace

Napi::Object hook_diagnostics_object(Napi::Env env, const HookDiagnosticsSnapshot &snapshot) {
    auto object = Napi::Object::New(env);
    object.Set("serverInstance", snapshot.server_instance);
    object.Set("discarded", Napi::BigInt::New(env, snapshot.discarded));
    auto records = Napi::Array::New(env, snapshot.records.size());
    for (std::size_t index = 0; index < snapshot.records.size(); ++index) {
        const auto &record = snapshot.records[index];
        auto copied = Napi::Object::New(env);
        copied.Set("hook", record.hook);
        switch (record.scope) {
        case HookScope::session:
            copied.Set("scope", "session");
            break;
        case HookScope::window:
            copied.Set("scope", "window");
            break;
        case HookScope::pane:
            copied.Set("scope", "pane");
            break;
        }
        copied.Set("subject", hook_subject_object(env, record.subject));
        copied.Set("target", env.Null());
        if (record.target) {
            auto target = Napi::Object::New(env);
            target.Set("session", Napi::BigInt::New(env, record.target->session.value));
            target.Set("windowLink", Napi::BigInt::New(env, record.target->window_link.value));
            target.Set("window", Napi::BigInt::New(env, record.target->window.value));
            target.Set("pane", Napi::BigInt::New(env, record.target->pane.value));
            copied.Set("target", target);
        }
        auto error = Napi::Error::New(env, record.error.message).Value();
        error.Set("name", "TmuxError");
        error.Set("code", std::string(tmux_error_code_name(record.error.code)));
        error.Set("operation", record.error.operation);
        error.Set("serverInstance", record.error.server_instance);
        error.Set("effects", "possible");
        copied.Set("error", error);
        records.Set(static_cast<std::uint32_t>(index), copied);
    }
    object.Set("records", records);
    return object;
}
} // namespace tmux_cxx::node_binding
