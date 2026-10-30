#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "hook/server_hook_events.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/rename_session_command.hpp"
#include "support/control_client.hpp"

#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
namespace {
/** @brief Assignment hooks retain command targets independently of global storage and later
 * selection changes. */
TEST(CommandAfterHooks, AssignmentsRetainCommandTargets) {
    const std::array<std::array<std::string_view, 4>, 6> cases{{
        {"set -tignored -ttarget prefix C-a", "after-set-option", "target", "ignored,target"},
        {"set -g -tignored -ttarget prefix C-a", "after-set-option", "target", "ignored,target"},
        {"set -g -tmissing prefix C-a", "after-set-option", "caller", "missing,"},
        {"set-hook -tignored -ttarget session-renamed ''", "after-set-hook", "target",
         "ignored,target"},
        {"set-hook -g -ttarget session-renamed ''", "after-set-hook", "target", "target,"},
        {"set-hook -g -tmissing session-renamed ''", "after-set-hook", "caller", "missing,"},
    }};
    /** @brief Each assignment retains its admitted hook even when its owner selects another window.
     */
    const auto verify = [](const auto &sample) {
        const auto &[command, hook_name, owner, flags] = sample;
        SCOPED_TRACE(command);
        Server server;
        const auto target = server.create_session("target", "/bin/cat");
        const auto caller = server.create_session("caller", "/bin/cat");
        ASSERT_TRUE(target && caller);
        for (const auto session : {target->id, caller->id})
            ASSERT_TRUE(server.set_hook(SessionHooks{session}, std::string(hook_name),
                                        "display -p '#{hook}:#{session_name}:#{window_index}:"
                                        "#{hook_flag_t_0},#{hook_flag_t_1}'"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog, std::string(command) + "; display -p tail:#{session_name}:#{window_index}");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(
            queue.enqueue(*list,
                          {std::nullopt, commands::CommandTarget{caller->id, caller->link,
                                                                 caller->window, caller->pane}},
                          commands::CommandSource::submitted));
        const auto primary = queue.advance_one(server, &catalog);
        ASSERT_TRUE(primary && primary->outcome);
        if (hook_name == "after-set-option") {
            EXPECT_EQ(server.session_prefix_keys(target->id)->prefix, key_table::control_key('a'));
            EXPECT_EQ(server.session_prefix_keys(caller->id)->prefix,
                      command.starts_with("set -g") ? key_table::control_key('a')
                                                    : key_table::control_key('b'));
        }
        for (const auto session : {target->id, caller->id})
            ASSERT_TRUE(server.unset_hook(SessionHooks{session}, hook_name));
        const auto later = server.create_window(owner == "target" ? target->id : caller->id, 4,
                                                "later", "/bin/cat");
        ASSERT_TRUE(later && server.select_window(later->id));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output, std::string(hook_name) + ":" + std::string(owner) +
                                             ":0:" + std::string(flags) + "\n");
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, "tail:caller:0\n");
        EXPECT_TRUE(queue.empty());
    };
    for (const auto &sample : cases)
        verify(sample);
}

/** @brief Read hooks retain the resolved target and parsed flags across selection changes and
 * assignment removal without replacing caller defaults. */
TEST(CommandAfterHooks, ReadCommandsRetainResolvedTarget) {
    const std::array<std::array<std::string_view, 5>, 6> cases{{
        {"display -p -tignored -ttarget:0 -Fignored -Frow", "after-display-message", "target",
         "ignored,row", "row\n"},
        {"lsp -as -tignored -ttarget:0 -Fignored -Frow -f1 -f0", "after-list-panes", "target",
         "ignored,row", ""},
        {"lsw -a -tignored -ttarget -Fignored -Frow -f1 -f0", "after-list-windows", "target",
         "ignored,row", ""},
        {"display -p -tmissing message", "after-display-message", "caller", ",", "message\n"},
        {"lsp -Fignored -Frow", "after-list-panes", "caller", "ignored,row", "row\n"},
        {"lsw -Fignored -Frow", "after-list-windows", "caller", "ignored,row", "row\n"},
    }};
    /** @brief Keep each command's retained-target assertion independent of other declarations. */
    const auto verify = [](const auto &sample) {
        const auto &[command, hook_name, owner, flags, primary_output] = sample;
        SCOPED_TRACE(command);
        Server server;
        const auto target = server.create_session("target", "/bin/cat");
        const auto caller = server.create_session("caller", "/bin/cat");
        ASSERT_TRUE(target && caller);
        for (const auto session : {target->id, caller->id})
            ASSERT_TRUE(
                server.set_hook(SessionHooks{session}, std::string(hook_name),
                                "display -p '#{hook}:#{session_name}:#{window_index}.#{pane_index}:"
                                "#{hook_flag_F_0},#{hook_flag_F_1}'"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog, std::string(command) +
                         "; display -p 'tail:#{session_name}:#{window_index}.#{pane_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(
            queue.enqueue(*list,
                          {std::nullopt, commands::CommandTarget{caller->id, caller->link,
                                                                 caller->window, caller->pane}},
                          commands::CommandSource::submitted));
        const auto primary = queue.advance_one(server, &catalog);
        ASSERT_TRUE(primary && primary->outcome);
        EXPECT_EQ(primary->outcome->output, primary_output);
        for (const auto session : {target->id, caller->id})
            ASSERT_TRUE(server.unset_hook(SessionHooks{session}, hook_name));
        const auto later = server.create_window(owner == "target" ? target->id : caller->id, 4,
                                                "later", "/bin/cat");
        ASSERT_TRUE(later && server.select_window(later->id));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output, std::string(hook_name) + ":" + std::string(owner) +
                                             ":0.0:" + std::string(flags) + "\n");
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, "tail:caller:0.0\n");
        EXPECT_TRUE(queue.empty());
    };
    for (const auto &sample : cases)
        verify(sample);
}

/** @brief Server-wide row enumeration still requires the command target used by stock hooks. */
TEST(CommandAfterHooks, ReadListsRequireTargetEvenForAllRows) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    for (const auto command : {"lsp -a -F row", "lsw -a -F row"}) {
        SCOPED_TRACE(command);
        const auto list = commands::CommandList::from_control_text(catalog, command);
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
        const auto primary = queue.advance_one(server, &catalog);
        ASSERT_TRUE(primary);
        ASSERT_FALSE(primary->outcome);
        EXPECT_EQ(primary->outcome.error().code, TmuxErrorCode::not_found);
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Untargeted hooks retain their client-derived target and parsed flags without replacing
 * queued caller defaults. */
TEST(CommandAfterHooks, UntargetedCommandsRetainClientTarget) {
    const std::array<std::array<std::string_view, 4>, 7> cases{{
        {"bind -Tignored -Tchosen x 'display-message -p bound'", "after-bind-key",
         "#{hook_argument_0}:#{hook_flag_T_0},#{hook_flag_T_1}", "x:ignored,chosen"},
        {"lsk -Tignored -Tchosen", "after-list-keys", "#{hook_flag_T_0},#{hook_flag_T_1}",
         "ignored,chosen"},
        {"unbind -Tchosen x", "after-unbind-key", "#{hook_argument_0}", "x"},
        {"unbind -aTchosen", "after-unbind-key", "#{hook_flag_a}", "1"},
        {"unbind -n z", "after-unbind-key", "#{hook_flag_n}", "1"},
        {"setb -bignored -bchosen -- bytes", "after-set-buffer",
         "#{hook_argument_0}:#{hook_flag_b_0},#{hook_flag_b_1}", "bytes:ignored,chosen"},
        {"ls -Fignored -Frow", "after-list-sessions", "#{hook_flag_F_0},#{hook_flag_F_1}",
         "ignored,row"},
    }};
    /** @brief Exercise each command independently so one missing declaration cannot hide another.
     */
    const auto verify = [](const auto &sample) {
        const auto &[command, hook_name, fact_format, facts] = sample;
        SCOPED_TRACE(command);
        Server server;
        const auto source = server.create_session("source", "/bin/cat");
        const auto recent = server.create_session("recent", "/bin/cat");
        ASSERT_TRUE(source && recent);
        ASSERT_TRUE(server.bind_key("chosen", "x", "display-message -p bound"));
        ASSERT_TRUE(server.bind_key("chosen", "y", "display-message -p other"));
        ASSERT_TRUE(server.set_hook(SessionHooks{source->id}, std::string(hook_name),
                                    "display-message -p wrong-owner"));
        ASSERT_TRUE(server.set_hook(
            SessionHooks{recent->id}, std::string(hook_name),
            "display-message -p '#{hook}:#{session_name}:#{window_index}.#{pane_index}:" +
                std::string(fact_format) + "'"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog,
            std::string(command) +
                "; display-message -p 'tail:#{session_name}:#{window_index}.#{pane_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(
            queue.enqueue(*list,
                          {std::nullopt, commands::CommandTarget{source->id, source->link,
                                                                 source->window, source->pane}},
                          commands::CommandSource::submitted));
        const auto primary = queue.advance_one(server, &catalog);
        ASSERT_TRUE(primary && primary->outcome);
        const auto later = server.create_window(recent->id, 4, "later", "/bin/cat");
        ASSERT_TRUE(later);
        ASSERT_TRUE(server.select_window(later->id));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output,
                  std::string(hook_name) + ":recent:0.0:" + std::string(facts) + "\n");
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, "tail:source:0.0\n");
        EXPECT_TRUE(queue.empty());
    };
    for (const auto &sample : cases)
        verify(sample);
}

/** @brief Server-wide commands remain usable without sessions and insert no targetless automatic
 * hooks. */
TEST(CommandAfterHooks, ServerWideCommandsNeedNoSession) {
    Server server;
    for (const auto name :
         {"after-bind-key", "after-list-keys", "after-unbind-key", "after-set-buffer",
          "after-list-sessions", "after-set-option", "after-set-hook"})
        ASSERT_TRUE(server.set_hook(GlobalSessionHooks{}, name, "display-message -p unexpected"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "bind -Tchosen x 'display-message -p bound'; setb -bchosen bytes; "
                 "ls -F row; lsk -Tchosen; unbind -aTchosen; set -g prefix C-a; "
                 "set-hook -g -tmissing session-renamed ''");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    for (int index = 0; index < 7; ++index) {
        const auto event = queue.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
        EXPECT_FALSE(event->hook);
        EXPECT_EQ(event->outcome->output.find("unexpected"), std::string::npos);
    }
    EXPECT_TRUE(queue.empty());
    EXPECT_TRUE(server.sessions().empty());
    EXPECT_EQ(server.read_paste_buffer("chosen"), "bytes");
    const auto later = server.create_session("later", "/bin/cat");
    ASSERT_TRUE(later);
    EXPECT_EQ(server.session_prefix_keys(later->id)->prefix, key_table::control_key('a'));
}

/** @brief Session creation hooks retain the new session while detached commands preserve caller
 * defaults and attachment. */
TEST(CommandAfterHooks, SessionCreationRetainsCreatedTarget) {
    for (const bool detached : {true, false}) {
        Server server;
        const auto source = server.create_session("source", "/bin/cat");
        ASSERT_TRUE(source);
        const auto client = test::attached_control_client(server, source->id);
        ASSERT_TRUE(client);
        ASSERT_TRUE(server.set_hook(SessionHooks{source->id}, "after-new-session",
                                    "display-message -p wrong-owner"));
        ASSERT_TRUE(server.set_hook(
            GlobalSessionHooks{}, "after-new-session",
            "display-message -p 'hook:#{session_name}:#{window_index}.#{pane_index} "
            "d=#{hook_flag_d} s=#{hook_flag_s_0},#{hook_flag_s_1} arg=#{hook_argument_0}'"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog, std::string{"new -signored -screated "} + (detached ? "-dd " : "") +
                         "/bin/cat; display-message -p "
                         "'tail:#{session_name}:#{window_index}.#{pane_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list,
                                  {*client, commands::CommandTarget{source->id, source->link,
                                                                    source->window, source->pane}},
                                  commands::CommandSource::submitted));
        const auto creation = queue.advance_one(server, &catalog);
        ASSERT_TRUE(creation && creation->outcome);
        ASSERT_EQ(server.sessions().size(), 2U);
        const auto created = server.sessions().back();
        EXPECT_EQ(server.clients().front().session, detached ? source->id : created.id);
        const auto later = server.create_window(created.id, 4, "later", "/bin/cat");
        ASSERT_TRUE(later);
        ASSERT_TRUE(server.select_window(later->id));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output, std::string{"hook:created:0.0 d="} +
                                             (detached ? "1" : "") +
                                             " s=ignored,created arg=/bin/cat\n");
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, detached ? "tail:source:0.0\n" : "tail:created:0.0\n");
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief New-window hooks retain the created pane and owning membership independently of detached
 * caller defaults and later selection. */
TEST(CommandAfterHooks, WindowCreationSeparatesHookAndCallerTargets) {
    for (const bool detached : {true, false}) {
        Server server;
        const auto source = server.create_session("source", "/bin/cat");
        const auto target = server.create_session("target", "/bin/cat");
        ASSERT_TRUE(source && target);
        ASSERT_TRUE(server.set_hook(SessionHooks{source->id}, "after-new-window",
                                    "display-message -p wrong-owner"));
        ASSERT_TRUE(server.set_hook(
            SessionHooks{target->id}, "after-new-window",
            "display-message -p 'hook:#{session_name}:#{window_index}.#{pane_index} "
            "n=#{hook_flag_n_0},#{hook_flag_n_1} d=#{hook_flag_d} arg=#{hook_argument_0}'"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog, std::string{"neww -tignored -ttarget:7 -nignored -ncreated "} +
                         (detached ? "-dd " : "") +
                         "/bin/cat; display-message -p "
                         "'tail:#{session_name}:#{window_index}.#{pane_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(
            queue.enqueue(*list,
                          {std::nullopt, commands::CommandTarget{source->id, source->link,
                                                                 source->window, source->pane}},
                          commands::CommandSource::submitted));
        const auto creation = queue.advance_one(server, &catalog);
        ASSERT_TRUE(creation && creation->outcome);
        const auto memberships = server.window_links(target->id);
        ASSERT_TRUE(memberships && memberships->size() == 2);
        const auto created = server.window(memberships->back().window);
        ASSERT_TRUE(created);
        ASSERT_TRUE(server.split_pane(created->pane, PaneSplitOrientation::left_right, "/bin/cat"));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output, std::string{"hook:target:7.0 n=ignored,created d="} +
                                             (detached ? "1" : "") + " arg=/bin/cat\n");
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, detached ? "tail:source:0.0\n" : "tail:target:7.0\n");
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Changed pane selection updates linked command context; already-active selection inserts
 * no hook and preserves caller defaults. */
TEST(CommandAfterHooks, PaneSelectionRunsOnlyForChangedPane) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto recent = server.create_session("recent", "/bin/cat");
    ASSERT_TRUE(source && recent);
    const auto active =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, recent->id, 9);
    ASSERT_TRUE(active && shared);
    ASSERT_TRUE(server.select_window(shared->id));
    for (const auto &session : {*source, *recent}) {
        ASSERT_TRUE(server.set_hook(
            SessionHooks{session.id}, "after-select-pane",
            "display-message -p 'owner=" + session.name +
                " #{session_name}:#{window_index}.#{pane_index} Z=#{hook_flag_Z}'"));
    }
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog,
        "selectp -tignored -t%" + std::to_string(source->pane.value) +
            " -ZZ; display-message -p 'tail:#{session_name}:#{window_index}.#{pane_index}'");
    ASSERT_TRUE(list);
    const commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{source->id, source->link, source->window, active->id}};
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    const auto selected = queue.advance_one(server, &catalog);
    ASSERT_TRUE(selected && selected->outcome);
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output, "owner=recent recent:9.0 Z=1\n");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(tail->outcome->output, "tail:recent:9.0\n");
    EXPECT_TRUE(queue.empty());

    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    const auto unchanged = queue.advance_one(server, &catalog);
    ASSERT_TRUE(unchanged && unchanged->outcome);
    const auto original_tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(original_tail && original_tail->outcome);
    EXPECT_EQ(original_tail->outcome->output, "tail:source:0.1\n");
    EXPECT_TRUE(queue.empty());

    const auto omitted = commands::CommandList::from_control_text(catalog, "select-pane");
    ASSERT_TRUE(omitted);
    ASSERT_TRUE(queue.enqueue(*omitted, context, commands::CommandSource::submitted));
    const auto changed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(changed && changed->outcome);
    ASSERT_TRUE(server.select_pane(source->pane));
    const auto retained = queue.advance_one(server, &catalog);
    ASSERT_TRUE(retained && retained->outcome);
    EXPECT_EQ(retained->outcome->output, "owner=source source:0.1 Z=\n");
    EXPECT_TRUE(queue.empty());
}

/** @brief Split hooks and caller defaults retain the created pane in its resolved linked
 * membership, including grouped repeated flags. */
TEST(CommandAfterHooks, SplitRetainsCreatedPaneAndMembership) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto recent = server.create_session("recent", "/bin/cat");
    ASSERT_TRUE(source && recent);
    const auto shared = server.link_window(source->window, recent->id, 7);
    ASSERT_TRUE(shared);
    ASSERT_TRUE(server.link_window(source->window, recent->id, 9));
    ASSERT_TRUE(server.set_hook(SessionHooks{source->id}, "after-split-window",
                                "display-message -p wrong-owner"));
    ASSERT_TRUE(
        server.set_hook(SessionHooks{recent->id}, "after-split-window",
                        "display-message -p '#{hook} #{session_name}:#{window_index}.#{pane_index} "
                        "arg=#{hook_argument_0} h=#{hook_flag_h} Z=#{hook_flag_Z}'"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "splitw -hh -ZZ -tignored -t%" + std::to_string(source->pane.value) +
                     " /bin/cat; display-message -p "
                     "'tail:#{session_name}:#{window_index}.#{pane_index}'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list,
                              {std::nullopt, commands::CommandTarget{source->id, source->link,
                                                                     source->window, source->pane}},
                              commands::CommandSource::submitted));
    const auto split = queue.advance_one(server, &catalog);
    ASSERT_TRUE(split && split->outcome);
    const auto panes = server.panes(source->window);
    ASSERT_TRUE(panes && panes->size() == 2);
    EXPECT_EQ(server.window_zoom(source->window)->pane, panes->back().id);
    ASSERT_TRUE(server.select_pane(source->pane));
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output, "after-split-window recent:7.1 arg=/bin/cat h=1 Z=1\n");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(tail->outcome->output, "tail:recent:7.1\n");
    EXPECT_TRUE(queue.empty());
}

/** @brief Resize hooks retain the selected linked pane and repeated flags without replacing caller
 * defaults. */
TEST(CommandAfterHooks, ResizeRetainsLinkedPaneAndFlags) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto recent = server.create_session("recent", "/bin/cat");
    ASSERT_TRUE(source && recent);
    const auto active =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    const auto shared = server.link_window(source->window, recent->id, 9);
    ASSERT_TRUE(active && shared);
    ASSERT_TRUE(server.select_window(shared->id));
    ASSERT_TRUE(server.set_hook(SessionHooks{source->id}, "after-resize-pane",
                                "display-message -p wrong-owner"));
    ASSERT_TRUE(
        server.set_hook(SessionHooks{recent->id}, "after-resize-pane",
                        "display-message -p '#{hook} #{session_name}:#{window_index}.#{pane_index} "
                        "arg=#{hook_argument_0} R=#{hook_flag_R} Z=#{hook_flag_Z} "
                        "x=#{hook_flag_x} xs=#{hook_flag_x_0},#{hook_flag_x_1}'"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{source->id, source->link, source->window, source->pane}};
    /** @brief Pair each resize form with its independently expected retained hook arguments. */
    struct Case {
        std::string_view flags; ///< Supported adjustment, including repeated occurrences.
        std::string_view facts; ///< Hook-visible values after parsing once.
    };
    const std::array cases{Case{"-RR 2", "arg=2 R=1 Z= x= xs=,\n"},
                           Case{"-x1 -x25", "arg= R= Z= x=25 xs=1,25\n"},
                           Case{"-ZZ", "arg= R= Z=1 x= xs=,\n"}};
    for (const auto &sample : cases) {
        SCOPED_TRACE(sample.flags);
        const auto list = commands::CommandList::from_control_text(
            catalog, "resizep -tignored -t%" + std::to_string(source->pane.value) + " " +
                         std::string(sample.flags) +
                         "; display-message -p 'tail:#{session_name}:#{window_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
        const auto initial = queue.advance_one(server, &catalog);
        ASSERT_TRUE(initial && initial->outcome);
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output,
                  "after-resize-pane recent:9.0 " + std::string(sample.facts));
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, "tail:source:0\n");
        EXPECT_TRUE(queue.empty());
    }
    EXPECT_EQ(server.window_zoom(source->window)->pane, source->pane);
}

/** @brief Layout hooks keep explicit memberships and pre-command pane context independently of the
 * caller and later selection. */
TEST(CommandAfterHooks, LayoutRetainsMembershipAndPane) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto recent = server.create_session("recent", "/bin/cat");
    ASSERT_TRUE(source && recent);
    const auto active =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(active);
    ASSERT_TRUE(server.link_window(source->window, recent->id, 7));
    for (const auto &session : {*source, *recent}) {
        ASSERT_TRUE(server.set_hook(
            SessionHooks{session.id}, "after-select-layout",
            "display-message -p 'owner=" + session.name +
                " #{session_name}:#{window_index}.#{pane_index} arg=#{hook_argument_0} "
                "n=#{hook_flag_n} p=#{hook_flag_p} t=#{hook_flag_t_0},#{hook_flag_t_1}'"));
    }
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{source->id, source->link, source->window, source->pane}};
    /** @brief Pair exact and omitted layout targets with their retained hook context. */
    struct Case {
        std::string_view command; ///< Parsed preset or cycle, with optional target.
        std::string_view output;  ///< Expected assignment owner, pane, and retained flags.
    };
    const std::array cases{
        Case{"selectl -tignored -trecent:7 even-vertical",
             "owner=recent recent:7.1 arg=even-vertical n= p= t=ignored,recent:7\n"},
        Case{"select-layout -trecent:7 -nn", "owner=recent recent:7.1 arg= n=1 p= t=recent:7,\n"},
        Case{"select-layout -trecent:7 -pp", "owner=recent recent:7.1 arg= n= p=1 t=recent:7,\n"},
        Case{"select-layout -n", "owner=source source:0.0 arg= n=1 p= t=,\n"}};
    for (const auto &sample : cases) {
        SCOPED_TRACE(sample.command);
        ASSERT_TRUE(server.select_pane(active->id));
        const auto list = commands::CommandList::from_control_text(
            catalog,
            std::string(sample.command) +
                "; display-message -p 'tail:#{session_name}:#{window_index}.#{pane_index}'");
        ASSERT_TRUE(list);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
        const auto initial = queue.advance_one(server, &catalog);
        ASSERT_TRUE(initial && initial->outcome);
        ASSERT_TRUE(server.select_pane(source->pane));
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome);
        EXPECT_EQ(hook->outcome->output, sample.output);
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_EQ(tail->outcome->output, "tail:source:0.0\n");
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Rename a shared noncurrent window using its target while keeping hook facts and caller
 * defaults independent. */
TEST(CommandAfterHooks, WindowRenamePreservesMembershipAndCaller) {
    Server server;
    const auto target = server.create_session("target", "/bin/cat");
    const auto caller = server.create_session("caller", "/bin/cat");
    ASSERT_TRUE(target && caller);
    const auto window = server.create_window(target->id, 4, "before", "/bin/cat");
    ASSERT_TRUE(window);
    ASSERT_TRUE(server.link_window(window->window, caller->id, 7));
    ASSERT_TRUE(server.set_hook(SessionHooks{target->id}, "after-rename-window",
                                "display-message -p '#{hook}|#{hook_argument_0}|#{hook_flag_t}|"
                                "#{session_name}|#{window_index}|#{window_name}|#{pane_index}|"
                                "#{hook_window_name}'"));
    ASSERT_TRUE(server.set_hook(SessionHooks{caller->id}, "after-rename-window",
                                "display-message -p wrong-owner"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "renamew -tignored -t target:4 'new #{session_name}-#{window_index}'; "
                 "display-message -p 'tail:#{session_name}:#{window_index}'");
    ASSERT_TRUE(list);
    commands::CommandContext context;
    context.current =
        commands::CommandTarget{caller->id, caller->link, caller->window, caller->pane};
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output,
              "after-rename-window|new #{session_name}-#{window_index}|target:4|"
              "target|4|new target-4|0|\n");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(tail->outcome->output, "tail:caller:0\n");
    EXPECT_TRUE(queue.empty());
    const auto renamed = server.window(window->window);
    ASSERT_TRUE(renamed);
    EXPECT_EQ(renamed->name, "new target-4");
    const auto selection = server.session_window_selection(target->id);
    ASSERT_TRUE(selection);
    EXPECT_EQ(selection->current_link, target->link);
}

/** @brief Expand a stock rename against its target while retaining the unexpanded hook argument. */
TEST(CommandAfterHooks, RenameFormatsUseTheTargetBeforeMutation) {
    Server server;
    const auto target = server.create_session("target", "/bin/cat");
    const auto caller = server.create_session("caller", "/bin/cat");
    ASSERT_TRUE(target && caller);
    ASSERT_TRUE(server.set_hook(SessionHooks{target->id}, "after-rename-session",
                                "display-message -p '#{hook_argument_0}|#{session_name}'"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename -t target 'new #{session_name}'; display-message -p '#{session_name}'");
    ASSERT_TRUE(list);
    commands::CommandContext context;
    context.current =
        commands::CommandTarget{caller->id, caller->link, caller->window, caller->pane};
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, context, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output, "new #{session_name}|new target\n");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(tail->outcome->output, "caller\n");
    const auto invalid = commands::CommandList::from_control_text(
        catalog, "rename -t 'new target' '#{unterminated'");
    ASSERT_TRUE(invalid);
    ASSERT_TRUE(queue.enqueue(*invalid, context, commands::CommandSource::submitted));
    const auto failed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(failed && !failed->outcome);
    EXPECT_EQ(failed->outcome.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(queue.empty());
}

/** @brief Preserve parsed command facts across mutations without leaking them into the caller. */
TEST(CommandAfterHooks, FormatsRetainArgumentsAndStayLocal) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    constexpr std::string_view fields =
        "#{hook}|#{hook_arguments}|#{hook_argument_0}|#{hook_argument_1}|"
        "#{hook_flag_t}|#{hook_flag_t_0}|#{hook_flag_t_1}|#{hook_session_name}|#{session_name}";
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "display-message -p '" + std::string(fields) +
                                    "'; "
                                    "display-message -a"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    auto list = commands::CommandList::from_control_text(
        catalog,
        "rename -t before 'name #{pane_id}'; display-message -p '" + std::string(fields) + "'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    list = commands::CommandList{};
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    ASSERT_TRUE(server.rename_session(session->id, "later"));
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output, "after-rename-session|-t before \"name #{pane_id}\"|name "
                                     "#{pane_id}||before|before|||later\n");
    const auto enumerated = queue.advance_one(server, &catalog);
    ASSERT_TRUE(enumerated && enumerated->outcome);
    EXPECT_NE(enumerated->outcome->output.find("hook_argument_0=name #{pane_id}\n"),
              std::string::npos);
    EXPECT_NE(enumerated->outcome->output.find("hook_flag_t_0=before\n"), std::string::npos);
    EXPECT_EQ(enumerated->outcome->output.find("hook_argument_1="), std::string::npos);
    EXPECT_EQ(enumerated->outcome->output.find("hook_session="), std::string::npos);
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(tail->outcome->output, "||||||||later\n");
    EXPECT_TRUE(queue.empty());
}

/** @brief Parse repeated target flags once and retain their ordered values for hook inspection. */
TEST(CommandAfterHooks, FormatsDescribeRepeatedFlags) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(
        server.set_hook(SessionHooks{session->id}, "after-rename-session",
                        "display-message -p '#{hook_arguments}|#{hook_argument_0}|"
                        "#{hook_flag_t}|#{hook_flag_t_0}|#{hook_flag_t_1}|#{hook_flag_t_2}'"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename -tignored -t before -- 'name with space'");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome);
    EXPECT_EQ(hook->outcome->output,
              "-t ignored -t before \"name with space\"|name with space|before|ignored|before|\n");
    EXPECT_TRUE(queue.empty());
}

/** @brief Keep hook lookup session-qualified while no-op selection preserves the caller's linked
 * membership. */
TEST(CommandAfterHooks, WindowSelectionSeparatesLookupAndCurrent) {
    for (const auto command :
         {"select-window -t target:0", "selectw -t target:1", "next -t target", "prev -t target"}) {
        SCOPED_TRACE(command);
        Server server;
        const auto target = server.create_session("target", "/bin/cat");
        const auto caller = server.create_session("caller", "/bin/cat");
        ASSERT_TRUE(target && caller);
        ASSERT_TRUE(server.create_window(target->id, 1, "target-second", "/bin/cat"));
        ASSERT_TRUE(server.create_window(caller->id, 1, "caller-second", "/bin/cat"));
        const auto shared = server.link_window(target->window, caller->id, 2);
        ASSERT_TRUE(shared);
        ASSERT_TRUE(server.select_window(shared->id));
        ASSERT_TRUE(server.set_hook(SessionHooks{target->id}, "after-select-window",
                                    "display-message -p 'hook:#{session_name}:#{window_index}'; "
                                    "select-window -t caller:0"));
        ASSERT_TRUE(server.set_hook(SessionHooks{caller->id}, "after-select-window",
                                    "set-buffer -b recursive wrong"));
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto list = commands::CommandList::from_control_text(
            catalog,
            std::string(command) + "; display-message -p 'tail:#{session_name}:#{window_index}'");
        ASSERT_TRUE(list);
        commands::CommandContext context;
        context.current =
            commands::CommandTarget{caller->id, shared->id, target->window, target->pane};
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*list, context, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        const auto initial = queue.advance_one(server, &catalog);
        ASSERT_TRUE(initial && initial->outcome);
        EXPECT_FALSE(initial->list_finished);
        const auto hook = queue.advance_one(server, &catalog);
        ASSERT_TRUE(hook && hook->outcome && hook->hook && hook->hook->target);
        EXPECT_EQ(hook->hook->description.name, "after-select-window");
        EXPECT_EQ(hook->hook->target->session, target->id);
        const bool unchanged = std::string_view(command) == "select-window -t target:0";
        EXPECT_EQ(hook->outcome->output, unchanged ? "hook:caller:2\n" : "hook:target:1\n");
        const auto nested = queue.advance_one(server, &catalog);
        ASSERT_TRUE(nested && nested->outcome && nested->hook);
        EXPECT_FALSE(nested->list_finished);
        const auto tail = queue.advance_one(server, &catalog);
        ASSERT_TRUE(tail && tail->outcome);
        EXPECT_FALSE(tail->hook);
        EXPECT_EQ(tail->outcome->output, unchanged ? "tail:caller:2\n" : "tail:target:1\n");
        EXPECT_TRUE(tail->list_finished);
        EXPECT_TRUE(queue.empty());
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
        EXPECT_FALSE(server.read_paste_buffer("recursive"));

        const auto failed =
            commands::CommandList::from_control_text(catalog, "select-window -t target:99");
        ASSERT_TRUE(failed);
        ASSERT_TRUE(queue.enqueue(*failed, context, commands::CommandSource::submitted));
        const auto error = queue.advance_one(server, &catalog);
        ASSERT_TRUE(error && !error->outcome);
        EXPECT_TRUE(error->list_finished);
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Exercise after-hook retention through a real native wait without adding stock syntax. */
struct AwaitAfterHook {
    using Request = bool; ///< Whether readiness reports an execution failure.
    static constexpr std::array operations{
        WaitForSignal::description.id}; ///< Real wait dependency.
    static constexpr commands::CommandDescription description{
        .name = "await-after-hook",
        .syntax = "await-after-hook [fail]",
        .aliases = {},
        .operations = operations,
        .after_hook = RenameSessionCommand::description.after_hook,
        .arguments = commands::CommandArgumentSyntax{{}, 0, 1}};
    ///< Fixture reuses a supported assignment while exercising a waiting invocation.
    /** @brief Select successful or failed resumption without retaining parser arguments. */
    static Result<Request> read(const commands::CommandArguments &parsed) {
        const auto arguments = parsed.positional();
        if (arguments.empty())
            return false;
        if (arguments.size() == 1 && arguments.front() == "fail")
            return true;
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "expected fail or no arguments"});
    }
    /** @brief Select the hook target once and suspend on an owned native signal registration. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  bool fail) {
        auto wait = WaitForSignal::execute(invocation.server, {"after-hook-release", std::nullopt});
        if (!wait)
            return std::unexpected(wait.error());
        if (invocation.context.current)
            invocation.after_hook_targets =
                commands::AfterHookTargets{*invocation.context.current, invocation.context.current};
        return commands::PendingCommand{
            std::nullopt,
            /** @brief Resume the existing wait without repeating target or hook selection. */
            [wait = std::move(*wait), fail](commands::CommandInvocation &) mutable
                -> Result<std::optional<commands::CommandOutcome>> {
                const auto ready = wait.poll();
                if (!ready)
                    return std::unexpected(ready.error());
                if (!*ready)
                    return std::optional<commands::CommandOutcome>{};
                if (fail)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::not_found, "fixture resumption failed"});
                return std::optional{
                    commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
            }};
    }
};

/** @brief Retain the selected body and target independently of later assignment and name changes.
 */
TEST(CommandAfterHooks, SelectsOnInvocationAndCompletesAfterDescendants) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    const auto other = server.create_session("caller", "/bin/cat");
    ASSERT_TRUE(session && other);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b selected original"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename -t before after; display-message -p '#{session_name}'");
    ASSERT_TRUE(list);
    commands::CommandContext context;
    context.current = commands::CommandTarget{other->id, other->link, other->window, other->pane};
    commands::CommandQueue queue;
    auto completion = queue.enqueue_observed(*list, context, commands::CommandSource::submitted);
    ASSERT_TRUE(completion);
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    EXPECT_FALSE(initial->list_finished);
    EXPECT_FALSE(server.read_paste_buffer("selected"));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b selected replacement"));
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome && hook->hook);
    EXPECT_EQ(hook->hook->description.name, "after-rename-session");
    ASSERT_TRUE(hook->hook->target);
    EXPECT_EQ(hook->hook->target->session, session->id);
    const auto &subject = std::get<CommandHookSubject>(hook->hook->subject);
    EXPECT_EQ(subject.name, "rename-session");
    ASSERT_TRUE(subject.arguments);
    EXPECT_EQ(subject.arguments->value('t'), "before");
    EXPECT_EQ(subject.arguments->positional().front(), "after");
    const auto selected = server.read_paste_buffer("selected");
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, "original");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_FALSE(tail->hook);
    EXPECT_EQ(tail->outcome->output, "caller\n");
    EXPECT_TRUE(tail->list_finished);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
}

/** @brief Preserve initial hook selection across waiting, replacement, and failed resumption. */
TEST(CommandAfterHooks, WaitingCommandRetainsSelectedBody) {
    for (const bool fail : {false, true}) {
        Server server;
        const auto session = server.create_session("waiting", "/bin/cat");
        ASSERT_TRUE(session);
        ASSERT_TRUE(server.set_hook(
            SessionHooks{session->id}, "after-rename-session",
            "display-message -p '#{hook}|#{hook_arguments}|"
            "#{hook_argument_0}|#{session_name}'; set-buffer -b retained original"));
        const auto &catalogs = ServerApiCatalogs::borrow(server);
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<AwaitAfterHook>());
        auto catalog = std::move(registry).freeze(catalogs.native_operations);
        ASSERT_TRUE(catalog);
        auto list = commands::CommandList::from_control_text(
            *catalog, fail ? "await-after-hook fail" : "await-after-hook");
        ASSERT_TRUE(list);
        commands::CommandContext context;
        context.current =
            commands::CommandTarget{session->id, session->link, session->window, session->pane};
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*list, context, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        const auto initial = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(initial && initial->outcome);
        EXPECT_TRUE(queue.waiting());
        EXPECT_FALSE(queue.advance_one(server, &*catalog));
        ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                    "set-buffer -b retained replacement"));
        ASSERT_TRUE(server.rename_session(session->id, "changed-during-wait"));
        ASSERT_TRUE(server.signal_wait_channel("after-hook-release"));
        const auto resumed = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(resumed);
        EXPECT_EQ(resumed->outcome.has_value(), !fail);
        EXPECT_FALSE(resumed->list_finished);
        const auto hook = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(hook && hook->outcome && hook->hook);
        EXPECT_EQ(hook->hook->target->session, session->id);
        EXPECT_EQ(hook->outcome->output,
                  fail ? "after-rename-session|fail|fail|changed-during-wait\n"
                       : "after-rename-session|||changed-during-wait\n");
        const auto stored = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(stored && stored->outcome);
        const auto value = server.read_paste_buffer("retained");
        ASSERT_TRUE(value);
        EXPECT_EQ(*value, "original");
        EXPECT_TRUE(queue.empty());
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
    }
}

/** @brief Suppress recursive after-hooks while preserving separate member failures and caller
 * commands. */
TEST(CommandAfterHooks, MemberFailuresRemainIndependentOfPrimarySuccess) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    const auto target = "$" + std::to_string(session->id.value);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "rename-session -t " + target +
                                    " inside; has-session -t missing; "
                                    "set-buffer -b skipped bad"));
    ASSERT_TRUE(server.set_hook_member(SessionHooks{session->id}, "after-rename-session", 7,
                                       "set-buffer -b sibling survived"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename-session -t before primary; set-buffer -b caller survived");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    for (unsigned count = 0; count != 4; ++count)
        ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.sessions().front().name, "inside");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_TRUE(server.read_paste_buffer("sibling"));
    EXPECT_TRUE(server.read_paste_buffer("caller"));
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics.front().error.code, TmuxErrorCode::not_found);
    EXPECT_EQ(diagnostics.front().invocation.description.name, "after-rename-session");
}

/** @brief Reject a complete after-hook batch under pressure without reversing the successful
 * rename. */
TEST(CommandAfterHooks, AdmissionFailurePreservesPrimaryEffect) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b unadmitted bad"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto rename =
        commands::CommandList::from_control_text(catalog, "rename-session -t before committed");
    const auto filler = commands::CommandList::from_control_text(catalog, "has-session -t before");
    ASSERT_TRUE(rename && filler);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*rename, {}, commands::CommandSource::submitted));
    for (std::size_t count = 1; count != commands::command_queue_item_limit; ++count)
        ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_FALSE(server.read_paste_buffer("unadmitted"));
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics.front().error.code, TmuxErrorCode::backpressure);
    EXPECT_EQ(diagnostics.front().error.operation, "after-rename-session");
    EXPECT_EQ(diagnostics.front().invocation.description.name, "after-rename-session");
}

/** @brief Charge command facts after the trigger retires and release them on completion or
 * cancellation. */
TEST(CommandAfterHooks, CapturedArgumentsRemainChargedThroughWaitingBody) {
    for (const bool cancel : {false, true}) {
        SCOPED_TRACE(cancel ? "cancel" : "complete");
        Server server;
        const auto session = server.create_session("before", "/bin/cat");
        ASSERT_TRUE(session);
        const auto &catalogs = ServerApiCatalogs::borrow(server);
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<AwaitAfterHook>());
        auto catalog = std::move(registry).freeze(catalogs.native_operations);
        ASSERT_TRUE(catalog);
        const auto wait = commands::CommandList::from_control_text(*catalog, "await-after-hook");
        ASSERT_TRUE(wait);
        const auto &description = *RenameSessionCommand::description.after_hook;
        const auto table =
            ServerHookTables::for_owner(server, SessionHooks{session->id}, description);
        ASSERT_TRUE(table);
        ASSERT_TRUE((*table)->replace(description.name, *wait));
        const auto rename = commands::CommandList::from_control_text(
            catalogs.stock_commands, "rename-session -t before " + std::string(128, 'a'));
        ASSERT_TRUE(rename);
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*rename, {}, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        const auto primary = queue.advance_one(server, &catalogs.stock_commands);
        ASSERT_TRUE(primary && primary->outcome);
        const auto waiting = queue.advance_one(server, &catalogs.stock_commands);
        ASSERT_TRUE(waiting && waiting->outcome);
        ASSERT_TRUE(queue.waiting());
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
        // The remaining bytes fit the waiting command, but not the captured rename arguments.
        const std::string message(commands::command_queue_byte_limit - 128, 'x');
        const auto crowded =
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted);
        ASSERT_FALSE(crowded);
        EXPECT_EQ(crowded.error().code, TmuxErrorCode::backpressure);
        if (cancel) {
            queue.clear();
        } else {
            ASSERT_TRUE(server.signal_wait_channel("after-hook-release"));
            const auto resumed = queue.advance_one(server, &catalogs.stock_commands);
            ASSERT_TRUE(resumed && resumed->outcome);
        }
        EXPECT_EQ(completion->state(), cancel ? commands::CommandCompletionState::cancelled
                                              : commands::CommandCompletionState::finished);
        EXPECT_EQ(server.sessions().front().name, std::string(128, 'a'));
        ASSERT_TRUE(queue.empty());
        ASSERT_TRUE(
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted));
    }
}
} // namespace
} // namespace tmux_cxx
