#include "commands/command_queue.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

#include <stdexcept>

namespace tmux_cxx {
namespace {
/** @brief Borrow real startup catalogs without creating any server during test discovery. */
const ServerApiCatalogs &hook_catalogs() {
    static const auto catalogs = build_server_api_catalogs();
    if (!catalogs)
        throw std::runtime_error(catalogs.error().message);
    return *catalogs;
}

/** @brief Resolve an entity-contributed hook declaration required by these ownership contracts. */
const HookDescription &hook_description(std::string_view name) {
    const auto *description = hook_catalogs().hooks.find(name);
    if (!description)
        throw std::runtime_error("missing built-in hook declaration");
    return *description;
}

/** @brief Prepare a real buffer mutation whose definition identity distinguishes assignments. */
commands::CommandList hook_body(std::string_view marker) {
    auto body = commands::CommandList::from_control_text(
        hook_catalogs().stock_commands, "set-buffer -b hook-hit " + std::string(marker));
    if (!body)
        throw std::runtime_error(body.error().message);
    return std::move(*body);
}

/** @brief Store one command body through a declaration's validated live owner. */
Result<void> assign_hook(Server &server, HookOwner owner, const HookDescription &description,
                         commands::CommandList body) {
    const auto table = ServerHookTables::for_owner(server, owner, description);
    if (!table)
        return std::unexpected(table.error());
    return (*table)->replace(description.name, std::move(body));
}

/** @brief Require a selected definition identity or an explicitly empty effective array. */
void expect_hook_body(const Server &server, const HookDescription &description,
                      std::optional<commands::CommandTarget> target,
                      const commands::CommandList *expected) {
    const auto selected = ServerHookTables::select(server, description, target);
    ASSERT_TRUE(selected);
    if (!expected) {
        EXPECT_TRUE(selected->empty());
        return;
    }
    ASSERT_EQ(selected->size(), 1U);
    EXPECT_EQ(selected->at(0).group_id(), expected->group_id());
}

/** @brief Share window and pane assignments through links while keeping session overrides local.
 */
TEST(HookOwnership, FollowsEntityIdentityAcrossLinkedSessions) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    const auto linked = server.link_window(first->window, second->id, 9);
    ASSERT_TRUE(linked);
    const commands::CommandTarget original{first->id, first->link, first->window, first->pane};
    const commands::CommandTarget shared{second->id, linked->id, first->window, first->pane};
    const auto global = hook_body("global");
    const auto local = hook_body("local");
    const auto pane = hook_body("pane");
    const auto &session_hook = hook_description("session-renamed");
    const auto &window_hook = hook_description("window-renamed");
    const auto &pane_hook = hook_description("pane-mode-changed");
    ASSERT_TRUE(assign_hook(server, GlobalSessionHooks{}, session_hook, global));
    ASSERT_TRUE(assign_hook(server, SessionHooks{first->id}, session_hook, local));
    expect_hook_body(server, session_hook, original, &local);
    expect_hook_body(server, session_hook, shared, &global);
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, window_hook, global));
    ASSERT_TRUE(assign_hook(server, WindowHooks{first->window}, window_hook, local));
    expect_hook_body(server, window_hook, shared, &local);
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, pane_hook, global));
    ASSERT_TRUE(assign_hook(server, WindowHooks{first->window}, pane_hook, local));
    ASSERT_TRUE(assign_hook(server, PaneHooks{first->pane}, pane_hook, pane));
    expect_hook_body(server, pane_hook, shared, &pane);
    const auto pane_table = ServerHookTables::for_owner(server, PaneHooks{first->pane}, pane_hook);
    ASSERT_TRUE(pane_table);
    ASSERT_TRUE((*pane_table)->unset(pane_hook.name));
    expect_hook_body(server, pane_hook, shared, &local);
    const auto window_table =
        ServerHookTables::for_owner(server, WindowHooks{first->window}, pane_hook);
    ASSERT_TRUE(window_table);
    ASSERT_TRUE((*window_table)->unset(pane_hook.name));
    expect_hook_body(server, pane_hook, shared, &global);
}

/** @brief Preserve an empty local override until unsetting it exposes the current parent body. */
TEST(HookOwnership, EmptyOverridesShadowLiveParentAssignments) {
    Server server;
    const auto session = server.create_session("base", "/bin/cat");
    ASSERT_TRUE(session);
    const commands::CommandTarget target{session->id, session->link, session->window,
                                         session->pane};
    const auto &description = hook_description("pane-mode-changed");
    const auto original = hook_body("original");
    const auto replacement = hook_body("replacement");
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, description, original));
    const auto local = ServerHookTables::for_owner(server, PaneHooks{session->pane}, description);
    ASSERT_TRUE(local);
    ASSERT_TRUE((*local)->replace(description.name, std::nullopt));
    expect_hook_body(server, description, target, nullptr);
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, description, replacement));
    expect_hook_body(server, description, target, nullptr);
    ASSERT_TRUE((*local)->unset(description.name));
    expect_hook_body(server, description, target, &replacement);
}

/** @brief Reject wrong scopes and stale target relationships without selecting unrelated owners.
 */
TEST(HookOwnership, RejectsWrongOwnersAndStaleRelationships) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    const auto &description = hook_description("session-renamed");
    const auto body = hook_body("session");
    ASSERT_TRUE(assign_hook(server, SessionHooks{first->id}, description, body));
    for (const HookOwner wrong :
         {HookOwner{WindowHooks{first->window}}, HookOwner{PaneHooks{first->pane}},
          HookOwner{GlobalWindowHooks{}}}) {
        const auto owner = ServerHookTables::for_owner(server, wrong, description);
        ASSERT_FALSE(owner);
        EXPECT_EQ(owner.error().code, TmuxErrorCode::invalid_argument);
    }
    const commands::CommandTarget mismatched{second->id, first->link, first->window, first->pane};
    const auto selected = ServerHookTables::select(server, description, mismatched);
    ASSERT_FALSE(selected);
    EXPECT_EQ(selected.error().code, TmuxErrorCode::not_found);
    ASSERT_TRUE(server.kill_session(first->id));
    const auto stale = ServerHookTables::for_owner(server, SessionHooks{first->id}, description);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
}

/** @brief Preserve linked-window assignments and selected definitions after their first session
 * closes. */
TEST(HookOwnership, RetainsDefinitionsAfterOwnerRemoval) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    const auto linked = server.link_window(first->window, second->id, 9);
    ASSERT_TRUE(linked);
    const commands::CommandTarget shared{second->id, linked->id, first->window, first->pane};
    const auto &description = hook_description("window-renamed");
    const auto body = hook_body("retained");
    ASSERT_TRUE(assign_hook(server, WindowHooks{first->window}, description, body));
    ASSERT_TRUE(server.kill_session(first->id));
    const auto selected = ServerHookTables::select(server, description, shared);
    ASSERT_TRUE(selected);
    ASSERT_EQ(selected->size(), 1U);
    ASSERT_TRUE(server.unlink_window(linked->id));
    const auto gone = ServerHookTables::for_owner(server, WindowHooks{shared.window}, description);
    ASSERT_FALSE(gone);
    EXPECT_EQ(gone.error().code, TmuxErrorCode::not_found);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(selected->at(0), {}, commands::CommandSource::submitted));
    const auto event = queue.advance_one(server, &hook_catalogs().stock_commands);
    ASSERT_TRUE(event.has_value());
    ASSERT_TRUE(event->outcome);
    const auto observed = server.read_paste_buffer("hook-hit");
    ASSERT_TRUE(observed);
    EXPECT_EQ(*observed, "retained");
}

/** @brief Resolve targetless session defaults without fabricating a window or pane owner. */
TEST(HookOwnership, TargetlessLookupUsesOnlySessionDefaults) {
    Server server;
    const auto body = hook_body("global");
    const auto &session = hook_description("session-renamed");
    const auto &window = hook_description("window-renamed");
    const auto &pane = hook_description("pane-mode-changed");
    ASSERT_TRUE(assign_hook(server, GlobalSessionHooks{}, session, body));
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, window, body));
    ASSERT_TRUE(assign_hook(server, GlobalWindowHooks{}, pane, body));
    expect_hook_body(server, session, std::nullopt, &body);
    expect_hook_body(server, window, std::nullopt, nullptr);
    expect_hook_body(server, pane, std::nullopt, nullptr);
}
} // namespace
} // namespace tmux_cxx
