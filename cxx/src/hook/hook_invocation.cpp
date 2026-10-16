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

#include "hook/hook_invocation.hpp"

#include "commands/command.hpp"
#include "hook/server_hook_tables.hpp"

namespace tmux_cxx {
std::size_t HookInvocation::text_bytes() const noexcept {
    return description.name.size() + 1 +
           std::visit(
               /** @brief Charge captured subject text without retaining a live entity or request.
                */
               [](const auto &value) {
                   using Subject = std::decay_t<decltype(value)>;
                   if constexpr (std::same_as<Subject, PaneHookSubject>) {
                       return value.window.name.size() + 1;
                   } else if constexpr (std::same_as<Subject, CommandHookSubject>) {
                       auto bytes = value.name.size() + 1;
                       for (const auto &argument : value.arguments)
                           bytes += argument.size() + 1;
                       return bytes;
                   } else {
                       return value.name.size() + 1;
                   }
               },
               subject);
}

Result<void> insert_hook_commands(commands::CommandInvocation &invocation,
                                  std::shared_ptr<const HookInvocation> hook,
                                  std::optional<commands::CommandTarget> lookup_target,
                                  std::optional<commands::CommandTarget> current_target) {
    auto members = ServerHookTables::select(invocation.server, hook->description, lookup_target);
    if (!members)
        return std::unexpected(members.error());
    std::vector<commands::CommandList> lists;
    lists.reserve(members->size());
    for (auto &[index, list] : *members) {
        (void)index;
        lists.push_back(std::move(list));
    }
    auto context = invocation.context;
    context.current = current_target;
    context.hook = std::move(hook);
    return invocation.insert(lists, std::move(context));
}
} // namespace tmux_cxx
