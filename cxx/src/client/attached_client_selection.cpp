/*
 * Copyright (c) 2015 Nicholas Marriott <nicholas.marriott@gmail.com>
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

#include "client/attached_client_selection.hpp"

#include "client/client.hpp"
#include "server/state.hpp"
#include "session/session_selection.hpp"

#include <array>
#include <unistd.h>

namespace tmux_cxx {
bool AttachedClientSelection::eligible(const Server &server, const Client &client,
                                       bool terminal_only) {
    return client.stock_identification_complete && client.session &&
           server.state_->sessions.contains(*client.session) &&
           (!terminal_only || (client.terminal && client.terminal->active()));
}

Result<void> AttachedClientSelection::require_terminal(const Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    if (!eligible(server, *entry->second, true))
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "client has no active ordinary terminal"});
    return {};
}

Result<ClientId> AttachedClientSelection::resolve(const Server &server,
                                                  const commands::CommandContext &context) {
    return resolve(server, context, false);
}

Result<ClientId> AttachedClientSelection::resolve_target(const Server &server,
                                                         std::string_view target) {
    if (target.ends_with(':'))
        target.remove_suffix(1);
    if (target.empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client target is empty"});
    for (const auto &[id, client] : server.state_->clients) {
        if (!eligible(server, *client, true))
            continue;
        std::array<char, 4096> storage{};
        if (::ttyname_r(client->terminal->input_descriptor(), storage.data(), storage.size()) != 0)
            continue;
        const std::string_view name{storage.data()};
        if (name == target || (name.starts_with("/dev/") && name.substr(5) == target))
            return id;
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::not_found, "attached terminal client does not exist"});
}

Result<ClientId>
AttachedClientSelection::resolve_terminal(const Server &server,
                                          const commands::CommandContext &context) {
    return resolve(server, context, true);
}

Result<ClientId> AttachedClientSelection::resolve(const Server &server,
                                                  const commands::CommandContext &context,
                                                  bool terminal_only) {
    if (context.client) {
        const auto invoking = server.state_->clients.find(*context.client);
        if (invoking == server.state_->clients.end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
        if (eligible(server, *invoking->second, terminal_only))
            return invoking->first;
    }
    const auto session = SessionSelection::most_recent(server);
    const Client *recent = nullptr;
    const Client *preferred = nullptr;
    for (const auto &[id, client] : server.state_->clients) {
        (void)id;
        if (!eligible(server, *client, terminal_only))
            continue;
        if (!recent || client->activity > recent->activity)
            recent = client.get();
        if (session && client->session == *session &&
            (!preferred || client->activity > preferred->activity))
            preferred = client.get();
    }
    if (preferred)
        return preferred->id;
    if (recent)
        return recent->id;
    return std::unexpected(TmuxError{TmuxErrorCode::not_found, terminal_only
                                                                   ? "no attached ordinary client"
                                                                   : "no attached client"});
}
} // namespace tmux_cxx
