#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <stdexcept>

namespace tmux_cxx {
namespace {
/** @brief Read one supported declaration through the public API, preserving all local override
 * states. */
HookSnapshot inspect_hook(const Server &server, HookOwner owner, std::string_view name) {
    const auto snapshot = server.hooks(owner);
    if (!snapshot)
        throw std::runtime_error(snapshot.error().message);
    const auto hook = std::ranges::find(snapshot->hooks, name, &HookSnapshot::name);
    if (hook == snapshot->hooks.end())
        throw std::runtime_error("expected hook declaration is missing");
    return *hook;
}

/** @brief Finish finite event work without sleeping or hiding a suspended or failed body. */
void finish_hook_work(Server &server) {
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    for (unsigned turn = 0; turn != 512 && !ServerCommandQueue::borrow(server).empty(); ++turn) {
        const auto event = ServerCommandQueue::advance_one(server, catalog);
        if (!event || !event->outcome)
            throw std::runtime_error("hook work suspended or failed");
    }
    if (!ServerCommandQueue::borrow(server).empty())
        throw std::runtime_error("hook work did not finish");
}

/** @brief Retain exact command arguments after caller disposal and execute the inspected definition
 * on a real entity event. */
TEST(HookOperations, AssignsInspectableDefinitionsAndDeliversEffects) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    finish_hook_work(server);
    const HookOwner owner = SessionHooks{session->id};
    std::string body = "setb -b hook-result 'spaces; $HOME'";
    ASSERT_TRUE(server.set_hook(owner, "session-renamed", body));
    body.assign("discarded caller storage");
    const auto snapshot = server.hooks(owner);
    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->server_instance, server.server_instance());
    EXPECT_EQ(snapshot->owner, owner);
    const auto stored = inspect_hook(server, owner, "session-renamed");
    EXPECT_EQ(stored.scope, HookScope::session);
    ASSERT_TRUE(stored.members);
    ASSERT_EQ(stored.members->size(), 1U);
    EXPECT_EQ(stored.members->front().index, 0U);
    EXPECT_EQ(
        stored.members->front().commands,
        (std::vector<CommandSnapshot>{{"set-buffer", {"-b", "hook-result", "spaces; $HOME"}}}));
    ASSERT_TRUE(server.rename_session(session->id, "after"));
    EXPECT_FALSE(server.read_paste_buffer("hook-result"));
    finish_hook_work(server);
    const auto result = server.read_paste_buffer("hook-result");
    ASSERT_TRUE(result);
    EXPECT_EQ(*result, "spaces; $HOME");
    ASSERT_TRUE(server.unset_hook(owner, "session-renamed"));
    EXPECT_EQ(stored.members->front().commands.front().arguments.back(), "spaces; $HOME");
}

/** @brief Preserve absent, empty, and indexed-empty assignments while sparse edits control actual
 * inherited execution. */
TEST(HookOperations, PreservesOverrideStatesAndSparseMemberOrder) {
    Server server;
    const auto session = server.create_session("first", "/bin/cat");
    ASSERT_TRUE(session);
    finish_hook_work(server);
    const HookOwner owner = SessionHooks{session->id};
    ASSERT_TRUE(
        server.set_hook(GlobalSessionHooks{}, "session-renamed", "setb -b selected global"));
    EXPECT_FALSE(inspect_hook(server, owner, "session-renamed").members);
    ASSERT_TRUE(server.set_hook(owner, "session-renamed", std::nullopt));
    auto local = inspect_hook(server, owner, "session-renamed");
    ASSERT_TRUE(local.members);
    EXPECT_TRUE(local.members->empty());
    ASSERT_TRUE(server.rename_session(session->id, "empty-override"));
    finish_hook_work(server);
    EXPECT_FALSE(server.read_paste_buffer("selected"));
    ASSERT_TRUE(server.set_hook(owner, "session-renamed", ""));
    local = inspect_hook(server, owner, "session-renamed");
    ASSERT_TRUE(local.members);
    ASSERT_EQ(local.members->size(), 1U);
    EXPECT_TRUE(local.members->front().commands.empty());
    auto appended = server.append_hook(owner, "session-renamed", "setb -b selected last");
    ASSERT_TRUE(appended);
    EXPECT_EQ(*appended, 1U);
    ASSERT_TRUE(server.remove_hook_member(owner, "session-renamed", 0).value());
    appended = server.append_hook(owner, "session-renamed", "setb -b selected first");
    ASSERT_TRUE(appended);
    EXPECT_EQ(*appended, 0U);
    ASSERT_TRUE(server.set_hook_member(owner, "session-renamed", 8, ""));
    local = inspect_hook(server, owner, "session-renamed");
    ASSERT_TRUE(local.members);
    ASSERT_EQ(local.members->size(), 3U);
    EXPECT_EQ(local.members->at(0).index, 0U);
    EXPECT_EQ(local.members->at(1).index, 1U);
    EXPECT_EQ(local.members->at(2).index, 8U);
    EXPECT_TRUE(local.members->at(2).commands.empty());
    ASSERT_TRUE(server.rename_session(session->id, "indexed"));
    finish_hook_work(server);
    EXPECT_EQ(server.read_paste_buffer("selected").value(), "last");
    for (const auto index : {0U, 1U, 8U})
        ASSERT_TRUE(server.remove_hook_member(owner, "session-renamed", index).value());
    EXPECT_FALSE(server.remove_hook_member(owner, "session-renamed", 8).value());
    local = inspect_hook(server, owner, "session-renamed");
    ASSERT_TRUE(local.members);
    EXPECT_TRUE(local.members->empty());
    ASSERT_TRUE(server.unset_hook(owner, "session-renamed").value());
    EXPECT_FALSE(server.unset_hook(owner, "session-renamed").value());
    EXPECT_FALSE(inspect_hook(server, owner, "session-renamed").members);
    ASSERT_TRUE(server.rename_session(session->id, "inherited"));
    finish_hook_work(server);
    EXPECT_EQ(server.read_paste_buffer("selected").value(), "global");
}

/** @brief Reject invalid bodies, unsupported triggers, wrong scopes, and stale owners before
 * changing stored definitions. */
TEST(HookOperations, ValidatesBeforeChangingAssignments) {
    Server server;
    const auto session = server.create_session("owned", "/bin/cat");
    ASSERT_TRUE(session);
    const HookOwner owner = SessionHooks{session->id};
    ASSERT_TRUE(server.set_hook(owner, "session-renamed", "setb -b retained original"));
    const auto before = server.hooks(owner).value();
    for (const std::string_view body :
         {"setb 'unterminated", "unknown-hook-command",
          "setb -b retained changed ; unknown-hook-command", "setb"}) {
        EXPECT_FALSE(server.set_hook(owner, "session-renamed", body));
        EXPECT_FALSE(server.append_hook(owner, "session-renamed", body));
        EXPECT_FALSE(server.set_hook_member(owner, "session-renamed", 0, body));
        EXPECT_EQ(server.hooks(owner).value(), before);
    }
    EXPECT_FALSE(server.read_paste_buffer("retained"));
    const auto unsupported = server.set_hook(owner, "after-unknown-command", "");
    ASSERT_FALSE(unsupported);
    EXPECT_EQ(unsupported.error().code, TmuxErrorCode::unsupported);
    for (const std::string_view name : {"", "session-renamed[0]", "session renamed"}) {
        const auto invalid = server.set_hook(owner, name, "");
        ASSERT_FALSE(invalid);
        EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
    }
    const auto wrong = server.set_hook(WindowHooks{session->window}, "session-renamed", "");
    ASSERT_FALSE(wrong);
    EXPECT_EQ(wrong.error().code, TmuxErrorCode::invalid_argument);
    ASSERT_TRUE(server.set_hook(WindowHooks{session->window}, "pane-mode-changed", ""));
    ASSERT_TRUE(server.set_hook(PaneHooks{session->pane}, "pane-mode-changed", std::nullopt));
    ASSERT_TRUE(server.set_hook(GlobalWindowHooks{}, "pane-mode-changed", ""));
    EXPECT_EQ(inspect_hook(server, WindowHooks{session->window}, "pane-mode-changed").scope,
              HookScope::pane);
    EXPECT_FALSE(inspect_hook(server, WindowHooks{session->window}, "window-renamed").members);
    EXPECT_EQ(server.hooks(owner).value(), before);
    ASSERT_TRUE(server.kill_session(session->id));
    const auto stale = server.set_hook(owner, "session-renamed", "");
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    EXPECT_FALSE(server.hooks(owner));
    EXPECT_FALSE(server.hooks(WindowHooks{session->window}));
    EXPECT_FALSE(server.hooks(PaneHooks{session->pane}));
}
} // namespace
} // namespace tmux_cxx
