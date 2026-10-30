#include "hook/hook_diagnostic_codec.hpp"

#include "commands/command_limits.hpp"
#include "hook/hook_description.hpp"
#include "hook/hook_limits.hpp"
#include "text/utf8.hpp"

#include <stdexcept>

namespace tmux_cxx::protocol::native {
namespace {
/** @brief Keep subject tags stable independently of C++ variant ordering. */
enum class HookSubjectTag : std::uint16_t { session, window, pane, command, explicit_fire };

/** @brief Charge owned string bytes and terminators before retaining diagnostic text. */
std::string read_diagnostic_text(NativePayloadReader &reader, std::size_t &remaining) {
    auto value = reader.string();
    if (value.size() >= remaining)
        throw std::invalid_argument("hook diagnostic text exceeds its bound");
    remaining -= value.size() + 1;
    return value;
}

/** @brief Reject empty identities without resolving the captured entity's current lifetime. */
std::uint64_t read_subject_identity(NativePayloadReader &reader) {
    const auto identity = reader.u64();
    if (identity == 0)
        throw std::invalid_argument("empty hook diagnostic identity");
    return identity;
}

/** @brief Copy a captured entity name while enforcing the native Unicode contract. */
std::string read_subject_name(NativePayloadReader &reader, std::size_t &remaining) {
    auto name = read_diagnostic_text(reader, remaining);
    if (!text::valid_utf8(name) || name.contains('\0'))
        throw std::invalid_argument("invalid hook diagnostic name");
    return name;
}

/** @brief Copy exact positional or flag bytes within the original command's argument bound. */
std::vector<std::string> read_command_values(NativePayloadReader &reader, std::size_t &text_left,
                                             std::size_t &values_left) {
    const auto count = reader.u32();
    if (count > values_left || count > reader.remaining().size() / 4)
        throw std::invalid_argument("invalid diagnostic command value count");
    values_left -= count;
    std::vector<std::string> values;
    values.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index)
        values.push_back(read_diagnostic_text(reader, text_left));
    return values;
}

/** @brief Encode argument bytes without reconstructing their original command-line spelling. */
void write_command_values(NativePayloadWriter &writer, const std::vector<std::string> &values) {
    writer.u32(static_cast<std::uint32_t>(values.size()));
    for (const auto &value : values)
        writer.string(value);
}

/** @brief Decode captured command facts with unique sorted flags and bounded occurrence counts. */
CommandHookSnapshot read_command_subject(NativePayloadReader &reader, std::size_t &text_left) {
    CommandHookSnapshot command{read_subject_name(reader, text_left), {}, {}};
    if (command.name.empty())
        throw std::invalid_argument("empty diagnostic command name");
    const auto count = reader.u32();
    if (count > 62 || count > reader.remaining().size() / 10)
        throw std::invalid_argument("invalid diagnostic flag count");
    std::size_t values_left = commands::command_group_argument_limit;
    std::size_t occurrences_left = commands::command_group_byte_limit;
    command.flags.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto name = reader.u16();
        const auto occurrences = reader.u32();
        if (!((name >= 'a' && name <= 'z') || (name >= 'A' && name <= 'Z') ||
              (name >= '0' && name <= '9')) ||
            (!command.flags.empty() && name <= command.flags.back().name) || occurrences == 0 ||
            occurrences > occurrences_left)
            throw std::invalid_argument("invalid diagnostic command flag");
        occurrences_left -= occurrences;
        auto values = read_command_values(reader, text_left, values_left);
        if (!values.empty() && values.size() != occurrences)
            throw std::invalid_argument("diagnostic flag values differ from occurrences");
        command.flags.push_back({static_cast<char>(name), occurrences, std::move(values)});
    }
    command.arguments = read_command_values(reader, text_left, values_left);
    return command;
}

/** @brief Decode one closed trigger alternative without consulting current server state. */
HookSubjectSnapshot read_hook_subject(NativePayloadReader &reader, std::size_t &text_left) {
    switch (static_cast<HookSubjectTag>(reader.u16())) {
    case HookSubjectTag::session:
        return SessionHookSubject{SessionId{read_subject_identity(reader)},
                                  read_subject_name(reader, text_left)};
    case HookSubjectTag::window:
        return WindowHookSubject{WindowId{read_subject_identity(reader)},
                                 read_subject_name(reader, text_left)};
    case HookSubjectTag::pane:
        return PaneHookSubject{
            PaneId{read_subject_identity(reader)},
            {WindowId{read_subject_identity(reader)}, read_subject_name(reader, text_left)}};
    case HookSubjectTag::command:
        return read_command_subject(reader, text_left);
    case HookSubjectTag::explicit_fire:
        return ExplicitHookSubject{};
    }
    throw std::invalid_argument("unknown hook diagnostic subject");
}

/** @brief Encode each trigger using stable tags, exact identities, and copied text. */
void write_hook_subject(NativePayloadWriter &writer, const HookSubjectSnapshot &subject) {
    std::visit(
        /** @brief Write only the fields belonging to the selected trigger alternative. */
        [&](const auto &value) {
            using Subject = std::decay_t<decltype(value)>;
            if constexpr (std::same_as<Subject, SessionHookSubject>) {
                writer.u16(static_cast<std::uint16_t>(HookSubjectTag::session));
                writer.u64(value.id.value);
                writer.string(value.name);
            } else if constexpr (std::same_as<Subject, WindowHookSubject>) {
                writer.u16(static_cast<std::uint16_t>(HookSubjectTag::window));
                writer.u64(value.id.value);
                writer.string(value.name);
            } else if constexpr (std::same_as<Subject, PaneHookSubject>) {
                writer.u16(static_cast<std::uint16_t>(HookSubjectTag::pane));
                writer.u64(value.id.value);
                writer.u64(value.window.id.value);
                writer.string(value.window.name);
            } else if constexpr (std::same_as<Subject, CommandHookSnapshot>) {
                writer.u16(static_cast<std::uint16_t>(HookSubjectTag::command));
                writer.string(value.name);
                writer.u32(static_cast<std::uint32_t>(value.flags.size()));
                for (const auto &flag : value.flags) {
                    writer.u16(static_cast<std::uint16_t>(flag.name));
                    writer.u32(flag.count);
                    write_command_values(writer, flag.values);
                }
                write_command_values(writer, value.arguments);
            } else {
                writer.u16(static_cast<std::uint16_t>(HookSubjectTag::explicit_fire));
            }
        },
        subject);
}
} // namespace

void write_hook_diagnostics_snapshot(NativePayloadWriter &writer,
                                     const HookDiagnosticsSnapshot &snapshot) {
    writer.string(snapshot.server_instance);
    writer.u64(snapshot.discarded);
    writer.u32(static_cast<std::uint32_t>(snapshot.records.size()));
    for (const auto &record : snapshot.records) {
        writer.string(record.hook);
        writer.u16(static_cast<std::uint16_t>(record.scope));
        write_hook_subject(writer, record.subject);
        writer.u16(record.target.has_value());
        if (record.target) {
            writer.u64(record.target->session.value);
            writer.u64(record.target->window_link.value);
            writer.u64(record.target->window.value);
            writer.u64(record.target->pane.value);
        }
        writer.u16(static_cast<std::uint16_t>(record.error.code));
        writer.string(record.error.message);
        writer.string(record.error.operation);
        writer.string(record.error.server_instance);
    }
}

HookDiagnosticsSnapshot read_hook_diagnostics_snapshot(NativePayloadReader &reader) {
    HookDiagnosticsSnapshot snapshot{reader.string(), {}, reader.u64()};
    if (snapshot.server_instance.empty() || !text::valid_utf8(snapshot.server_instance))
        throw std::invalid_argument("invalid hook diagnostic server identity");
    const auto count = reader.u32();
    if (count > hook_diagnostic_count_limit || count > reader.remaining().size() / 24)
        throw std::invalid_argument("invalid hook diagnostic count");
    snapshot.records.reserve(count);
    std::size_t text_left = hook_diagnostic_byte_limit;
    for (std::uint32_t index = 0; index < count; ++index) {
        auto hook = read_diagnostic_text(reader, text_left);
        const auto encoded_scope = reader.u16();
        if (!valid_hook_name(hook) || encoded_scope > static_cast<std::uint16_t>(HookScope::pane))
            throw std::invalid_argument("invalid hook diagnostic declaration");
        const auto scope = static_cast<HookScope>(encoded_scope);
        auto subject = read_hook_subject(reader, text_left);
        if ((std::holds_alternative<SessionHookSubject>(subject) && scope != HookScope::session) ||
            (std::holds_alternative<WindowHookSubject>(subject) && scope != HookScope::window) ||
            (std::holds_alternative<PaneHookSubject>(subject) && scope != HookScope::pane))
            throw std::invalid_argument("hook diagnostic subject has the wrong scope");
        std::optional<HookTargetSnapshot> target;
        const auto present = reader.u16();
        if (present > 1)
            throw std::invalid_argument("invalid hook diagnostic target presence");
        if (present != 0)
            target = {SessionId{read_subject_identity(reader)},
                      WindowLinkId{read_subject_identity(reader)},
                      WindowId{read_subject_identity(reader)},
                      PaneId{read_subject_identity(reader)}};
        TmuxError error{
            static_cast<TmuxErrorCode>(reader.u16()), read_diagnostic_text(reader, text_left),
            read_diagnostic_text(reader, text_left), read_diagnostic_text(reader, text_left)};
        if (error.code == TmuxErrorCode::none || tmux_error_code_name(error.code) == "unknown" ||
            !text::valid_utf8(error.message) || !text::valid_utf8(error.operation) ||
            (!error.server_instance.empty() && error.server_instance != snapshot.server_instance))
            throw std::invalid_argument("invalid hook diagnostic failure");
        snapshot.records.push_back(
            {std::move(hook), scope, std::move(subject), target, std::move(error)});
    }
    return snapshot;
}
} // namespace tmux_cxx::protocol::native
