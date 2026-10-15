#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <tuple>

namespace tmux_cxx {
namespace {
/** @brief Execute one prepared file while collecting its successful command output. */
std::string execute_file(commands::CommandQueue &queue, Server &server) {
    std::string output;
    while (!queue.empty()) {
        auto event = queue.advance_one(server);
        if (!event)
            throw std::logic_error("literal configuration unexpectedly suspended");
        if (event->outcome)
            output += event->outcome->output;
    }
    return output;
}
} // namespace

/** @brief Preserve line failure groups and one shared target context across the complete file. */
TEST(CommandFile, LineFailuresPreserveLaterLinesAndSharedCurrentTarget) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    auto session = server.create_session("configuration", "/bin/cat");
    ASSERT_TRUE(session);
    auto panes = server.panes(session->window);
    ASSERT_TRUE(panes && panes->size() == 1);
    const auto pane = panes->front().id;
    auto split = server.split_pane(pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(split);
    const auto target = "%" + std::to_string(pane.value);
    const auto text = "select-pane -t " + target +
                      "\n"
                      "paste-buffer -b absent -t " +
                      target +
                      " ; set-buffer -b skipped never\n"
                      "set-buffer -b later retained; display-message -p '#{pane_id}'\n";
    auto file = commands::CommandList::from_configuration_text(catalogs->stock_commands, text,
                                                               "shared.conf");
    ASSERT_TRUE(file) << file.error().message;
    EXPECT_EQ(file->group_id(), commands::CommandGroupId{});
    ASSERT_EQ(file->entries().size(), 5U);
    EXPECT_EQ(file->entries()[1].group, file->entries()[2].group);
    EXPECT_NE(file->entries()[2].group, file->entries()[3].group);
    EXPECT_EQ(file->entries()[3].group, file->entries()[4].group);
    EXPECT_EQ(file->entries()[0].location.file, file->entries()[4].location.file);
    EXPECT_EQ(*file->entries()[0].location.file, "shared.conf");
    EXPECT_EQ(file->entries()[4].location.line, 3U);
    auto retained = *file;
    file = commands::CommandList::from_configuration_text(catalogs->stock_commands, "", "empty");
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(retained, {}, commands::CommandSource::submitted));
    const auto selected = queue.advance_one(server);
    ASSERT_TRUE(selected && selected->outcome);
    ASSERT_TRUE(selected->location.file);
    EXPECT_EQ(*selected->location.file, "shared.conf");
    EXPECT_EQ(selected->location.line, 1U);
    ASSERT_TRUE(server.select_pane(split->id));
    const auto failed = queue.advance_one(server);
    ASSERT_TRUE(failed && !failed->outcome);
    EXPECT_EQ(failed->location.line, 2U);
    EXPECT_EQ(failed->outcome.error().message.find("shared.conf:"), std::string::npos);
    EXPECT_EQ(execute_file(queue, server), target + "\n");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_EQ(*server.read_paste_buffer("later"), "retained");
}

/** @brief Parse continuations and quoted newlines without losing physical diagnostic locations. */
TEST(CommandFile, PhysicalLinesAndLiteralArgumentsSurviveParserInputDestruction) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    std::string text = "# preface\r\nset-buffer -b joined hel\\\nlo; set-buffer -b empty ''\n"
                       "set-buffer -b quoted 'first\n  second'\n";
    std::string filename = "physical.conf";
    auto file =
        commands::CommandList::from_configuration_text(catalogs->stock_commands, text, filename);
    ASSERT_TRUE(file);
    text.clear();
    filename.clear();
    ASSERT_EQ(file->entries().size(), 3U);
    EXPECT_EQ(file->entries()[0].location.line, 3U);
    EXPECT_EQ(file->entries()[1].location.line, 3U);
    EXPECT_EQ(file->entries()[2].location.line, 5U);
    EXPECT_EQ(file->entries()[0].group, file->entries()[1].group);
    EXPECT_NE(file->entries()[1].group, file->entries()[2].group);
    Server server;
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*file, {}, commands::CommandSource::submitted));
    EXPECT_TRUE(execute_file(queue, server).empty());
    EXPECT_EQ(*server.read_paste_buffer("joined"), "hello");
    EXPECT_FALSE(server.read_paste_buffer("empty"));
    EXPECT_EQ(*server.read_paste_buffer("quoted"), "first\nsecond");
}

/** @brief Inspect continued numeric targets and quoted comment markers through logical token bytes.
 */
TEST(CommandFile, LogicalLookaheadPreservesContinuedLiteralTokens) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    for (const auto &[text, name, expected, line] :
         {std::tuple{"set-buffer -b percent %1\\\n2\n", "percent", "%12", 2U},
          std::tuple{"set-buffer -b comment 'start\n#\\\n:literal\nend'\n", "comment",
                     "start\n#:literal\nend", 4U}}) {
        const auto file = commands::CommandList::from_configuration_text(catalogs->stock_commands,
                                                                         text, "lookahead.conf");
        EXPECT_TRUE(file) << file.error().message;
        if (!file)
            continue;
        ASSERT_EQ(file->entries().size(), 1U);
        EXPECT_EQ(file->entries()[0].location.line, line);
        commands::CommandQueue queue;
        ASSERT_TRUE(queue.enqueue(*file, {}, commands::CommandSource::submitted));
        EXPECT_TRUE(execute_file(queue, server).empty());
        const auto stored = server.read_paste_buffer(name);
        ASSERT_TRUE(stored);
        EXPECT_EQ(*stored, expected);
    }
}

/** @brief Reject the entire file before execution when later syntax, arguments, or grammar fail. */
TEST(CommandFile, WholeFileValidationRejectsUnsupportedGrammarBeforeEffects) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto numeric = commands::CommandList::from_configuration_text(
        catalogs->stock_commands, "set-buffer -b numeric $123\n", "numeric");
    ASSERT_TRUE(numeric) << numeric.error().message;
    Server server;
    commands::CommandQueue numeric_queue;
    ASSERT_TRUE(numeric_queue.enqueue(*numeric, {}, commands::CommandSource::submitted));
    EXPECT_TRUE(execute_file(numeric_queue, server).empty());
    EXPECT_EQ(*server.read_paste_buffer("numeric"), "$123");
    for (const auto suffix :
         {"set-buffer -b broken", "set-buffer -b broken 'unfinished", "$NAME", "NAME=value",
          "%if 1", "set-buffer { value }", "set-buffer -b expanded \"$NAME\"",
          "set-buffer -b continued $\\\nHOME", "set-buffer -b continued $\\\n{HOME}",
          "set-buffer -b continued \"$\\\nHOME\"", "set-buffer -b home ~/x",
          "set-buffer -b escape \\n", "; set-buffer x", "set-buffer -b directive %12bad"}) {
        const auto file = commands::CommandList::from_configuration_text(
            catalogs->stock_commands, "set-buffer -b never effect\n" + std::string(suffix),
            "invalid.conf");
        EXPECT_FALSE(file) << suffix;
        if (file)
            continue;
        EXPECT_NE(file.error().message.find("invalid.conf:2:"), std::string::npos) << suffix;
    }
    for (const auto value : {"\"\n~\"", "prefix\"\n~\""}) {
        const auto file = commands::CommandList::from_configuration_text(
            catalogs->stock_commands, "set-buffer -b home " + std::string(value), "tilde.conf");
        EXPECT_FALSE(file) << value;
        if (file)
            continue;
        EXPECT_NE(file.error().message.find("tilde.conf:2:"), std::string::npos) << value;
    }
    const auto literals = commands::CommandList::from_configuration_text(
        catalogs->stock_commands, "set-buffer -b literal '$NAME ~ { %if }'; # comment\n",
        "literal");
    ASSERT_TRUE(literals);
    EXPECT_NE(literals->group_id(), commands::CommandGroupId{});
    EXPECT_FALSE(server.read_paste_buffer("never"));
}

/** @brief Bound complete files independently of the unchanged control and packed-group limits. */
TEST(CommandFile, FileBoundsAndExistingFrontendContractsRemainDistinct) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto &catalog = catalogs->stock_commands;
    auto empty = commands::CommandList::from_configuration_text(catalog, "# comment\n\n", "empty");
    ASSERT_TRUE(empty);
    EXPECT_EQ(empty->size(), 0U);
    EXPECT_EQ(empty->group_id(), commands::CommandGroupId{});
    EXPECT_FALSE(commands::CommandList::from_control_text(catalog, "set-buffer x\nset-buffer y"));
    EXPECT_TRUE(commands::CommandList::from_control_text(catalog, "set-buffer '$NAME'"));
    const auto value = std::string(35U * 1024U, 'x');
    const auto large = "set-buffer -b first '" + value + "'\nset-buffer -b second '" + value + "'";
    EXPECT_TRUE(commands::CommandList::from_configuration_text(catalog, large, "large"));
    EXPECT_FALSE(commands::CommandList::from_control_text(catalog, large));
    EXPECT_FALSE(commands::CommandList::from_configuration_text(
        catalog, "set-buffer '" + std::string(70U * 1024U, 'x') + "'", "command-too-large"));
    EXPECT_FALSE(commands::CommandList::from_configuration_text(
        catalog, "#" + std::string(1024U * 1024U, 'x'), "too-large"));
    std::string excessive_arguments;
    for (unsigned index = 0; index != 5; ++index)
        excessive_arguments += "set-buffer '" + std::string(60U * 1024U, 'x') + "'\n";
    EXPECT_FALSE(commands::CommandList::from_configuration_text(catalog, excessive_arguments,
                                                                "too-many-bytes"));
    EXPECT_FALSE(commands::CommandList::from_configuration_text(catalog, "set-buffer x",
                                                                std::string(4097, 'x')));
    EXPECT_FALSE(commands::CommandList::from_configuration_text(catalog, "set-buffer x",
                                                                std::string("bad\0name", 8)));
    std::string configuration;
    for (unsigned index = 0; index != 256; ++index)
        configuration += "set-buffer x\n";
    EXPECT_TRUE(commands::CommandList::from_configuration_text(catalog, configuration, "at-limit"));
    configuration += "set-buffer x\n";
    EXPECT_FALSE(
        commands::CommandList::from_configuration_text(catalog, configuration, "over-limit"));
}
} // namespace tmux_cxx
