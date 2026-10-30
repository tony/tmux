#include "commands/tmux_format.hpp"
#include "session/operations/list_sessions_command.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Malformed formats fail even when the listing has no rows to expand. */
TEST(TmuxFormat, EmptyListingsStillValidateGrammar) {
    Server server;
    commands::CommandContext command_context{};
    commands::CommandInvocation invocation{server, command_context};
    const std::array<std::string, 2> arguments{"-F", "#{unterminated"};
    const auto parsed =
        commands::CommandArguments::parse(*ListSessionsCommand::description.arguments, arguments);
    ASSERT_TRUE(parsed);
    auto request = ListSessionsCommand::read(*parsed);
    ASSERT_TRUE(request);
    const auto listed = ListSessionsCommand::execute(invocation, std::move(*request));
    ASSERT_FALSE(listed);
    EXPECT_EQ(listed.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Escaped hashes and aliases expand once without interpreting substituted session names. */
TEST(TmuxFormat, EscapesNeverReparseSnapshotText) {
    const SessionSnapshot session{SessionId{1}, WindowId{2},      WindowLinkId{3},
                                  PaneId{4},    "name#{pane_id}", 1};
    commands::TmuxFormatContext context;
    context.session = commands::SessionFormatValues{session, 7, 2};
    const auto format = commands::TmuxFormat::compile(
        "##{session_name}:#{session_name}:#S:#{session_windows}:#{session_attached}");
    ASSERT_TRUE(format);
    const auto expanded = format->expand(context);
    ASSERT_TRUE(expanded);
    EXPECT_EQ(*expanded, "#{session_name}:name#{pane_id}:name#{pane_id}:7:2");
}

/** @brief Modern conditional grammar remains bounded and declares stock formatting adaptations. */
TEST(TmuxFormat, BoundedGrammarAndDeclaredAdaptations) {
    commands::TmuxFormatContext context;
    context.session = commands::SessionFormatValues{
        {SessionId{1}, WindowId{2}, WindowLinkId{3}, PaneId{4}, "name", 1}, 7, 2};
    const auto format = commands::TmuxFormat::compile(
        "#{?session_id,yes}:#{?missing,no,session_id,selected,fallback}:#{line}:#{?#x,yes,no}");
    ASSERT_TRUE(format);
    const auto expanded = format->expand(context);
    ASSERT_TRUE(expanded);
    EXPECT_EQ(*expanded, "yes:selected::no");
    EXPECT_FALSE(commands::TmuxFormat::compile("#{==:one}"));
    EXPECT_FALSE(commands::TmuxFormat::compile("#{?session_id,safe,#(forbidden)}"));
    std::string nested = "text";
    for (unsigned depth = 0; depth != 33; ++depth)
        nested = "#{?session_id," + nested + ",}";
    EXPECT_FALSE(commands::TmuxFormat::compile(nested));
    EXPECT_FALSE(commands::TmuxFormat::compile(std::string(65537, 'x')));
    std::string oversized(1024 * 1024 + 1, 'x');
    EXPECT_FALSE(commands::append_command_output(oversized, ""));
    EXPECT_EQ(oversized.size(), 1024 * 1024 + 1);
    EXPECT_FALSE(commands::TmuxFormat::truth("0"));
    EXPECT_TRUE(commands::TmuxFormat::truth("00"));
    namespace stock = protocol::tmux;
    for (const auto mode : {stock::ConnectionMode::command, stock::ConnectionMode::control}) {
        const auto forward = stock::TmuxCompatibilityPolicy{}.assess(
            stock::legacy_profile, stock::ProtocolDirection::stock_client_to_cxx_server, mode);
        for (const auto name :
             {"pane_history_bytes_use_terminal_storage", "format_line_uses_enumeration_ordinal",
              "pane_hook_formats_include_window"}) {
            EXPECT_TRUE(std::ranges::contains(forward.quirks, name));
            stock::StockConnectionCompatibility retained;
            retained.mode = mode;
            stock::retain_protocol_quirks(forward, retained);
            EXPECT_TRUE(std::ranges::contains(retained.quirks, name));
            const auto reverse = stock::TmuxCompatibilityPolicy{}.assess(
                stock::legacy_profile, stock::ProtocolDirection::cxx_client_to_stock_server, mode);
            EXPECT_FALSE(std::ranges::contains(reverse.quirks, name));
        }
    }
}
} // namespace tmux_cxx
