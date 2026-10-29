/*
 * Copyright (c) 2012 George Nachman <tmux@georgester.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * Copyright (c) 2013 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "hook/format_fields.hpp"

#include <array>
#include <charconv>

namespace tmux_cxx {
namespace {
using commands::FormatField;
using commands::FormatFieldCatalog;
using commands::FormatValue;

constexpr std::array session_fields{
    FormatField<SessionHookSubject>{
        "hook_session", /** @brief Preserve the event-time session identity. */
        [](const SessionHookSubject &subject) { return subject.id; }},
    FormatField<SessionHookSubject>{
        "hook_session_name", /** @brief Borrow the name captured before later mutations or deletion.
                              */
        [](const SessionHookSubject &subject) { return std::string_view(subject.name); }}};
///< Session fields belong to the captured subject, independently of hook target resolution.
constexpr std::array window_fields{
    FormatField<WindowHookSubject>{"hook_window", /** @brief Preserve the shared-window identity
                                                     independently of memberships. */
                                   [](const WindowHookSubject &subject) { return subject.id; }},
    FormatField<WindowHookSubject>{
        "hook_window_name", /** @brief Borrow the shared window's name at the triggering change. */
        [](const WindowHookSubject &subject) { return std::string_view(subject.name); }}};
///< Window events and modern pane events share captured window fields.
constexpr std::array pane_fields{FormatField<PaneHookSubject>{
    "hook_pane", /** @brief Preserve the pane identity without borrowing a live program. */
    [](const PaneHookSubject &subject) { return subject.id; }}};
///< Pane-specific field, composed with the captured window catalog.
constexpr std::array command_fields{FormatField<CommandHookSubject>{
    "hook_arguments", /** @brief Render the retained parse using normalized flag order and modern
                         escaping. */
    [](const CommandHookSubject &subject) { return subject.arguments->display(); }}};
///< Command facts remain separate from entity-event identities.
constexpr FormatFieldCatalog<SessionHookSubject> session_catalog{
    session_fields}; ///< Validated session declarations.
constexpr FormatFieldCatalog<WindowHookSubject> window_catalog{
    window_fields}; ///< Validated shared-window declarations.
constexpr FormatFieldCatalog<PaneHookSubject> pane_catalog{
    pane_fields}; ///< Validated pane declarations.
constexpr FormatFieldCatalog<CommandHookSubject> command_catalog{
    command_fields}; ///< Validated command declarations.
constexpr FormatFieldCatalog<ExplicitHookSubject> explicit_catalog{
    std::array<FormatField<ExplicitHookSubject>, 0>{}};
///< Explicit firing contributes only the common hook name.

/** @brief Select the catalog owned by this closed hook-subject alternative. */
template <class Subject> const FormatFieldCatalog<Subject> &subject_catalog() {
    if constexpr (std::same_as<Subject, SessionHookSubject>)
        return session_catalog;
    else if constexpr (std::same_as<Subject, WindowHookSubject>)
        return window_catalog;
    else if constexpr (std::same_as<Subject, PaneHookSubject>)
        return pane_catalog;
    else if constexpr (std::same_as<Subject, CommandHookSubject>)
        return command_catalog;
    else
        return explicit_catalog;
}

/** @brief Accept only canonical nonnegative decimal suffixes within the available value count. */
std::optional<std::size_t> field_index(std::string_view text, std::size_t count) {
    if (text.empty() || (text.size() > 1 && text.front() == '0'))
        return std::nullopt;
    std::size_t index = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
    if (error != std::errc{} || end != text.data() + text.size() || index >= count)
        return std::nullopt;
    return index;
}

/** @brief Read indexed positional and flag values from one retained parse. */
std::optional<FormatValue> read_argument(std::string_view name,
                                         const commands::CommandArguments &arguments) {
    if (name.starts_with("hook_argument_")) {
        const auto index = field_index(name.substr(14), arguments.positional().size());
        return index ? std::optional<FormatValue>{std::string_view(arguments.positional()[*index])}
                     : std::nullopt;
    }
    if (!name.starts_with("hook_flag_") || name.size() < 11)
        return std::nullopt;
    const auto suffix = name.substr(10);
    const auto *flag = arguments.flag(suffix.front());
    if (!flag)
        return std::nullopt;
    if (suffix.size() == 1)
        return flag->values.empty() ? FormatValue{true}
                                    : FormatValue{std::string_view(flag->values.back())};
    if (suffix[1] != '_')
        return std::nullopt;
    const auto index = field_index(suffix.substr(2), flag->values.size());
    return index ? std::optional<FormatValue>{std::string_view(flag->values[*index])}
                 : std::nullopt;
}
} // namespace

std::optional<commands::FormatValue> read_hook_format_field(std::string_view name,
                                                            const HookInvocation &hook) {
    if (name == "hook")
        return hook.description.name;
    return std::visit(
        /** @brief Read only the fields supplied by this event or command subject. */
        [&]<class Subject>(const Subject &subject) -> std::optional<FormatValue> {
            if (auto value = subject_catalog<Subject>().read(name, subject))
                return value;
            if constexpr (std::same_as<Subject, PaneHookSubject>)
                return window_catalog.read(name, subject.window);
            else if constexpr (std::same_as<Subject, CommandHookSubject>)
                return read_argument(name, *subject.arguments);
            else
                return std::nullopt;
        },
        hook.subject);
}

std::vector<std::pair<std::string, commands::FormatValue>>
hook_format_fields(const HookInvocation &hook) {
    std::vector<std::pair<std::string, FormatValue>> fields{{"hook", hook.description.name}};
    /** @brief Materialize static declarations while borrowing their captured subject text. */
    const auto collect = [&]<class Subject>(const Subject &subject) {
        for (const auto &field : subject_catalog<Subject>().fields())
            fields.emplace_back(field.name, field.get(subject));
    };
    std::visit(
        /** @brief Compose subject-owned fields and present indexed argument values. */
        [&]<class Subject>(const Subject &subject) {
            collect(subject);
            if constexpr (std::same_as<Subject, PaneHookSubject>) {
                collect(subject.window);
            } else if constexpr (std::same_as<Subject, CommandHookSubject>) {
                const auto &arguments = *subject.arguments;
                for (std::size_t index = 0; index < arguments.positional().size(); ++index)
                    fields.emplace_back("hook_argument_" + std::to_string(index),
                                        std::string_view(arguments.positional()[index]));
                for (const auto &flag : arguments.flags()) {
                    const auto name = std::string("hook_flag_") + flag.name;
                    fields.emplace_back(name,
                                        flag.values.empty()
                                            ? FormatValue{true}
                                            : FormatValue{std::string_view(flag.values.back())});
                    for (std::size_t index = 0; index < flag.values.size(); ++index)
                        fields.emplace_back(name + "_" + std::to_string(index),
                                            std::string_view(flag.values[index]));
                }
            }
        },
        hook.subject);
    return fields;
}
} // namespace tmux_cxx
