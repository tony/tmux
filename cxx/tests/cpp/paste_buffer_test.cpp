#include "commands/command_queue.hpp"
#include "pane/pane_output_reader.hpp"
#include "paste_buffer/operations/paste_buffer_command.hpp"
#include "paste_buffer/operations/set_buffer_command.hpp"
#include "paste_buffer/pane_paste.hpp"
#include "paste_buffer/paste_buffer.hpp"
#include "paste_buffer/paste_buffer_native_codec.hpp"
#include "paste_buffer/paste_buffer_store.hpp"
#include "server/api_catalogs.hpp"
#include "support/pane_output.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <stdexcept>

namespace tmux_cxx {

/** @brief Named paste buffers preserve arbitrary bytes and require explicit deletion. */
TEST(ServerPasteBuffers, NamedStoragePreservesBytesAndDeletion) {
    Server server;
    const std::string bytes{'a', '\0', static_cast<char>(0xff), '\n', 'b'};

    ASSERT_TRUE(server.set_paste_buffer("shared", bytes));
    const auto stored = server.read_paste_buffer("shared");
    ASSERT_TRUE(stored);
    EXPECT_EQ(*stored, bytes);

    ASSERT_TRUE(server.set_paste_buffer("shared", "replacement"));
    EXPECT_EQ(server.read_paste_buffer("shared"), "replacement");
    ASSERT_TRUE(server.delete_paste_buffer("shared"));
    const auto deleted = server.read_paste_buffer("shared");
    ASSERT_FALSE(deleted);
    EXPECT_EQ(deleted.error().code, TmuxErrorCode::not_found);
}

/** @brief Pasting maps line feeds to carriage returns and admits the complete buffer atomically. */
TEST(ServerPasteBuffers, PasteIntoPaneUsesTmuxLineSeparator) {
    Server server;
    const auto session = server.create_session("paste", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.paste_top_buffer(session->pane));
    ASSERT_FALSE(server.read_pane_text(session->pane)->input_pending);
    ASSERT_TRUE(server.set_paste_buffer("commands", "first\nsecond"));
    ASSERT_TRUE(server.paste_top_buffer(session->pane));
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);

    ASSERT_TRUE(server.paste_buffer_into_pane("commands", session->pane));
    const auto text = server.read_pane_text(session->pane);
    ASSERT_TRUE(text);
    EXPECT_TRUE(text->input_pending);
    EXPECT_EQ(server.read_paste_buffer("commands"), "first\nsecond");

    const std::string capacity(paste_buffer_byte_limit, 'x');
    ASSERT_TRUE(server.set_paste_buffer("capacity", capacity));
    const auto rejected = server.paste_buffer_into_pane("capacity", session->pane);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    const auto automatic = server.add_paste_buffer(capacity);
    ASSERT_TRUE(automatic);
    ASSERT_TRUE(automatic->has_value());
    const auto rejected_top = server.paste_top_buffer(session->pane);
    ASSERT_FALSE(rejected_top);
    EXPECT_EQ(rejected_top.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(server.read_paste_buffer((*automatic)->name), capacity);
    const auto stale = server.paste_top_buffer(PaneId{});
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
}

/** @brief Replacing or classifying a buffer moves it newest without changing default automatic
 * selection. */
TEST(PasteBufferStore, ReplacementAndDefaultSelectionFollowClassification) {
    PasteBufferStore store;
    ASSERT_TRUE(store.set("buffer0", "reserved", 1));
    const auto first = store.add("automatic", 2);
    ASSERT_TRUE(first);
    ASSERT_TRUE(first->has_value());
    EXPECT_EQ((*first)->name, "buffer1");
    ASSERT_TRUE(store.set("named", "latest named", 3));
    ASSERT_NE(store.top(), nullptr);
    EXPECT_EQ(store.top()->name, "buffer1");
    ASSERT_TRUE(store.set("buffer1", "named replacement", 4));
    EXPECT_EQ(store.top(), nullptr);
    const auto snapshots = store.snapshots();
    ASSERT_EQ(snapshots.size(), 3U);
    EXPECT_EQ(snapshots[0].name, "buffer1");
    EXPECT_FALSE(snapshots[0].automatic);
    EXPECT_EQ(snapshots[0].revision, 4U);
    EXPECT_EQ(snapshots[1].name, "named");
    EXPECT_EQ(snapshots[2].name, "buffer0");
}

/** @brief Automatic eviction preserves all named buffers and rejects named conversion beyond its
 * separate bound. */
TEST(PasteBufferStore, IndependentLimitsPreserveNamedBytes) {
    PasteBufferStore store;
    ASSERT_TRUE(store.set("buffer0", "reserved", 1));
    for (std::size_t index = 1; index < paste_buffer_named_limit; ++index) {
        ASSERT_TRUE(store.set("named" + std::to_string(index), "named", index + 1));
    }
    const auto full_named = store.set("too-many", "rejected", 51);
    ASSERT_FALSE(full_named);
    EXPECT_EQ(full_named.error().code, TmuxErrorCode::backpressure);
    for (std::size_t index = 0; index < paste_buffer_automatic_limit; ++index) {
        ASSERT_TRUE(store.add("automatic", 51 + index));
    }
    const auto newest = store.add("latest", 101);
    ASSERT_TRUE(newest);
    ASSERT_TRUE(newest->has_value());
    EXPECT_EQ((*newest)->name, "buffer51");
    EXPECT_EQ(store.find("buffer1"), nullptr);
    ASSERT_NE(store.find("buffer0"), nullptr);
    EXPECT_EQ(store.find("buffer0")->bytes, "reserved");
    ASSERT_NE(store.find("named49"), nullptr);
    const auto snapshots = store.snapshots();
    EXPECT_EQ(snapshots.size(), 100U);
    EXPECT_EQ(std::ranges::count(snapshots, true, &PasteBufferSnapshot::automatic), 50);
    const auto conversion = store.set("buffer51", "not admitted", 102);
    ASSERT_FALSE(conversion);
    EXPECT_EQ(conversion.error().code, TmuxErrorCode::backpressure);
    ASSERT_NE(store.top(), nullptr);
    EXPECT_EQ(store.top()->name, "buffer51");
    EXPECT_EQ(store.top()->bytes, "latest");
    EXPECT_EQ(store.top()->revision, 101U);
}

/** @brief Empty and rejected automatic input preserves name allocation and the server mutation
 * sequence. */
TEST(ServerPasteBuffers, EmptyAndRejectedCreationPreserveRevision) {
    Server server;
    ASSERT_TRUE(server.set_paste_buffer("named", "retained"));
    const auto empty = server.add_paste_buffer("");
    ASSERT_TRUE(empty);
    EXPECT_FALSE(empty->has_value());
    const auto rejected = server.add_paste_buffer(std::string(paste_buffer_byte_limit + 1, 'x'));
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    const std::string bytes{'a', '\0', static_cast<char>(0xff)};
    const auto added = server.add_paste_buffer(bytes);
    ASSERT_TRUE(added);
    ASSERT_TRUE(added->has_value());
    EXPECT_EQ((*added)->name, "buffer0");
    EXPECT_EQ((*added)->revision, 2U);
    EXPECT_EQ((*added)->byte_count, bytes.size());
    EXPECT_EQ(server.read_paste_buffer((*added)->name), bytes);
    ASSERT_TRUE(server.set_paste_buffer("named", ""));
    const auto listed = server.paste_buffers();
    ASSERT_TRUE(listed);
    ASSERT_EQ(listed->size(), 2U);
    EXPECT_EQ(listed->back().revision, 1U);
    EXPECT_EQ(server.read_paste_buffer("named"), "retained");
}

/** @brief Default paste validates an ended target even when no automatic buffer exists. */
TEST(ServerPasteBuffers, ClosedDefaultTargetRejectsBeforeNoop) {
    Server server;
    const auto session = server.create_session("ended", "/bin/true");
    ASSERT_TRUE(session);
    ASSERT_TRUE(test::await_pane_pty_close(server, session->pane));
    const auto text = server.read_pane_text(session->pane);
    ASSERT_TRUE(text);
    EXPECT_FALSE(text->input_open);
    const auto pasted = server.paste_top_buffer(session->pane);
    ASSERT_FALSE(pasted);
    EXPECT_EQ(pasted.error().code, TmuxErrorCode::closed);
    EXPECT_TRUE(server.paste_buffers()->empty());
}

/** @brief Stock argument variants distinguish default automatic operations from explicit named
 * requests. */
TEST(PasteBufferCommands, DefaultAndNamedRequestsRemainTyped) {
    /** @brief Parse the declared stock syntax before selecting the native storage request. */
    const auto read =
        [](std::span<const std::string> arguments) -> Result<SetBufferCommand::Request> {
        const auto parsed =
            commands::CommandArguments::parse(*SetBufferCommand::description.arguments, arguments);
        if (!parsed)
            return std::unexpected(parsed.error());
        return SetBufferCommand::read(*parsed);
    };
    const auto automatic = read(std::array<std::string, 1>{"data"});
    ASSERT_TRUE(automatic);
    EXPECT_TRUE(std::holds_alternative<AddPasteBuffer::Request>(*automatic));
    const auto named = read(std::array<std::string, 3>{"-b", "named", "data"});
    ASSERT_TRUE(named);
    EXPECT_TRUE(std::holds_alternative<SetPasteBuffer::Request>(*named));
    const auto escaped = read(std::array<std::string, 2>{"--", "-data"});
    ASSERT_TRUE(escaped);
    EXPECT_EQ(std::get<AddPasteBuffer::Request>(*escaped).bytes, "-data");
    EXPECT_FALSE(read(std::array<std::string, 1>{"-w"}));
    const auto top_arguments = commands::CommandArguments::parse(
        *PasteBufferCommand::description.arguments, std::array<std::string, 2>{"-t", "%1"});
    ASSERT_TRUE(top_arguments);
    const auto top = PasteBufferCommand::read(*top_arguments);
    ASSERT_TRUE(top);
    EXPECT_FALSE(top->name);
    ASSERT_TRUE(top->target);
    EXPECT_EQ(std::get<PaneId>(*top->target), PaneId{1});
    const auto invalid_target = commands::CommandArguments::parse(
        *PasteBufferCommand::description.arguments, std::array<std::string, 2>{"-t", "1"});
    ASSERT_TRUE(invalid_target);
    EXPECT_FALSE(PasteBufferCommand::read(*invalid_target));
    EXPECT_FALSE(commands::CommandArguments::parse(*PasteBufferCommand::description.arguments,
                                                   std::array<std::string, 3>{"-t", "%1", "-r"}));
}

/** @brief Reusable paste definitions resolve queued panes and live offsets without changing
 * command or session selection. */
TEST(PasteBufferCommands, TargetsPreserveQueuedMembership) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto named =
        catalogs->stock_commands.define(std::array<std::string, 3>{"paste-buffer", "-b", "named"});
    ASSERT_TRUE(named) << named.error().message;
    const auto automatic =
        catalogs->stock_commands.define(std::array<std::string, 3>{"pasteb", "-t", ":.+"});
    ASSERT_TRUE(automatic) << automatic.error().message;

    Server server;
    const auto source = server.create_session("paste-source", "/bin/cat");
    const auto other = server.create_session("paste-other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto shared = server.link_window(source->window, other->id, 7);
    const auto split =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(shared && split);
    ASSERT_TRUE(server.set_paste_buffer("named", "named input"));
    ASSERT_TRUE(server.add_paste_buffer("automatic input"));
    commands::CommandContext context{
        std::nullopt, commands::CommandTarget{other->id, shared->id, source->window, source->pane}};
    commands::CommandInvocation invocation{server, context};

    ASSERT_TRUE(named->prepare().execute(invocation));
    EXPECT_TRUE(server.read_pane_text(source->pane)->input_pending);
    EXPECT_FALSE(server.read_pane_text(split->id)->input_pending);
    EXPECT_FALSE(server.read_pane_text(other->pane)->input_pending);
    EXPECT_EQ(server.window(source->window)->pane, split->id);

    auto prepared = automatic->prepare();
    ASSERT_TRUE(server.select_pane(source->pane));
    ASSERT_TRUE(prepared.execute(invocation));
    EXPECT_TRUE(server.read_pane_text(split->id)->input_pending);
    EXPECT_EQ(server.window(source->window)->pane, source->pane);
    EXPECT_EQ(server.session_window_selection(other->id)->current_link, other->link);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->window_link, shared->id);
    EXPECT_EQ(context.current->pane, source->pane);

    context.client = ClientId{999};
    const auto stale = named->prepare().execute(invocation);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
}

/** @brief Waiting pastes retain bytes, hook definitions, arguments, and pane context while other
 * commands progress and nested hooks stay suppressed. */
TEST(PasteBufferCommands, BackpressureRetainsSelectedBytesAndPane) {
    Server server;
    const auto session =
        server.create_session("waiting-paste", "stty raw -echo; printf paste-ready; exec /bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(test::await_pane_output(server, session->pane, "paste-ready"));
    const auto initial_output = PaneOutputReader::tail(server, session->pane);
    ASSERT_TRUE(initial_output);
    const auto split =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(split);
    ASSERT_TRUE(server.select_pane(session->pane));
    const std::string_view drained = "prefill-drained";
    std::string prefill(paste_buffer_byte_limit, 'x');
    prefill.replace(prefill.size() - drained.size(), drained.size(), drained);
    ASSERT_TRUE(server.set_paste_buffer("prefill", prefill));
    ASSERT_TRUE(server.paste_buffer_into_pane("prefill", session->pane));

    const std::string_view selected = "selected-paste";
    std::string bytes(paste_buffer_byte_limit, 'p');
    bytes.replace(bytes.size() - selected.size(), selected.size(), selected);
    ASSERT_TRUE(server.set_paste_buffer("selected", bytes));
    ASSERT_TRUE(server.set_paste_buffer("nested", "nested-original"));
    ASSERT_TRUE(server.set_hook(
        SessionHooks{session->id}, "after-paste-buffer",
        "display-message -p '#{hook}|#{hook_flag_b}|#{hook_flag_b_0}|#{hook_flag_b_1}|"
        "#{session_name}|#{pane_index}'; paste-buffer -b nested"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "pasteb -b ignored -bselected; set-buffer -b completed yes");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(
        queue.enqueue(*list,
                      {std::nullopt, commands::CommandTarget{session->id, session->link,
                                                             session->window, session->pane}},
                      commands::CommandSource::submitted));
    const auto fired = queue.advance_one(server, &catalog);
    ASSERT_TRUE(fired && fired->outcome);
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.advance_one(server, &catalog));
    EXPECT_FALSE(server.read_paste_buffer("completed"));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-paste-buffer",
                                "set-buffer -b replaced-hook wrong"));

    const auto independent = commands::CommandList::from_control_text(
        catalog, "set-buffer -b selected replacement-paste; select-pane -t %" +
                     std::to_string(split->id.value) + "; delete-buffer -b selected");
    ASSERT_TRUE(independent);
    commands::CommandQueue other;
    ASSERT_TRUE(other.enqueue(*independent, {}, commands::CommandSource::submitted));
    for (unsigned step = 0; step < 3; ++step) {
        const auto event = other.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
    }
    EXPECT_TRUE(other.empty());
    EXPECT_EQ(test::read_pane_output_bytes(server, *initial_output, prefill.size()), prefill);
    const auto paste_output = PaneOutputReader::tail(server, session->pane);
    ASSERT_TRUE(paste_output);
    const auto resumed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_EQ(resumed->kind, commands::CommandQueueEventKind::resumed);
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome && hook->hook);
    EXPECT_EQ(hook->outcome->output,
              "after-paste-buffer|selected|ignored|selected|waiting-paste|0\n");
    const auto nested = queue.advance_one(server, &catalog);
    ASSERT_TRUE(nested && nested->outcome && nested->hook);
    ASSERT_TRUE(queue.waiting());
    ASSERT_TRUE(server.set_paste_buffer("nested", "nested-replacement"));
    EXPECT_EQ(test::read_pane_output_bytes(server, *paste_output, bytes.size()), bytes);
    const auto nested_output = PaneOutputReader::tail(server, session->pane);
    ASSERT_TRUE(nested_output);
    const auto nested_resumed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(nested_resumed && nested_resumed->outcome && nested_resumed->hook);
    EXPECT_EQ(nested_resumed->kind, commands::CommandQueueEventKind::resumed);
    const auto completed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(completed && completed->outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.read_paste_buffer("completed"), "yes");
    EXPECT_EQ(test::read_pane_output_bytes(server, *nested_output, 15), "nested-original");
    EXPECT_FALSE(server.read_paste_buffer("replaced-hook"));
    EXPECT_FALSE(server.read_pane_text(split->id)->input_pending);
    EXPECT_EQ(server.window(session->window)->pane, split->id);
}

/** @brief Cancelling a waiting queue discards its selected paste and suffix without affecting
 * admitted input. */
TEST(PasteBufferCommands, CancellationDiscardsUnadmittedBytes) {
    Server server;
    const auto session = server.create_session("cancelled-paste",
                                               "stty raw -echo; printf paste-ready; exec /bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(test::await_pane_output(server, session->pane, "paste-ready"));
    const auto initial_output = PaneOutputReader::tail(server, session->pane);
    ASSERT_TRUE(initial_output);
    const std::string_view drained = "prefill-drained";
    std::string prefill(paste_buffer_byte_limit, 'x');
    prefill.replace(prefill.size() - drained.size(), drained.size(), drained);
    ASSERT_TRUE(server.set_paste_buffer("prefill", prefill));
    ASSERT_TRUE(server.paste_buffer_into_pane("prefill", session->pane));
    ASSERT_TRUE(server.add_paste_buffer("cancelled-bytes"));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-paste-buffer",
                                "set-buffer -b cancelled-hook wrong"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "paste-buffer; set-buffer -b skipped yes");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto fired = queue.advance_one(server, &catalog);
    ASSERT_TRUE(fired && fired->outcome);
    ASSERT_TRUE(queue.waiting());
    queue.clear();
    EXPECT_EQ(test::read_pane_output_bytes(server, *initial_output, prefill.size()), prefill);
    EXPECT_FALSE(queue.advance_one(server, &catalog));
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_FALSE(server.read_paste_buffer("cancelled-hook"));
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);
}

/** @brief Removing a waiting paste's pane fails only its command group and never selects another
 * pane. */
TEST(PasteBufferCommands, RemovedTargetFailsWaitingGroup) {
    Server server;
    const auto session = server.create_session("removed-paste", "/bin/cat");
    const auto other = server.create_session("other-paste", "/bin/cat");
    ASSERT_TRUE(session && other);
    ASSERT_TRUE(server.set_paste_buffer("full", std::string(paste_buffer_byte_limit, 'x')));
    ASSERT_TRUE(server.paste_buffer_into_pane("full", session->pane));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-paste-buffer",
                                "set-buffer -b retained-hook yes"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "paste-buffer -b full -t %" + std::to_string(session->pane.value) +
                     "; set-buffer -b skipped yes");
    const auto following =
        commands::CommandList::from_control_text(catalog, "set-buffer -b later yes");
    ASSERT_TRUE(list && following);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.enqueue(*following, {}, commands::CommandSource::submitted));
    const auto fired = queue.advance_one(server, &catalog);
    ASSERT_TRUE(fired && fired->outcome);
    ASSERT_TRUE(queue.waiting());
    ASSERT_TRUE(server.kill_session(session->id));
    const auto resumed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(resumed);
    ASSERT_FALSE(resumed->outcome);
    EXPECT_EQ(resumed->outcome.error().code, TmuxErrorCode::not_found);
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    const auto retained = queue.advance_one(server, &catalog);
    ASSERT_TRUE(retained && retained->outcome && retained->hook);
    EXPECT_EQ(server.read_paste_buffer("retained-hook"), "yes");
    const auto completed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(completed && completed->outcome);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.read_paste_buffer("later"), "yes");
    EXPECT_FALSE(server.read_pane_text(other->pane)->input_pending);
}

/** @brief Input closure retires a waiting paste without admitting bytes or running its group
 * suffix. */
TEST(PasteBufferCommands, ClosedInputFailsWaitingGroup) {
    Server server;
    const auto session = server.create_session("closing-paste", "/bin/true");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.set_paste_buffer("full", std::string(paste_buffer_byte_limit, 'x')));
    ASSERT_TRUE(server.paste_buffer_into_pane("full", session->pane));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-paste-buffer",
                                "set-buffer -b retained-hook yes"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "paste-buffer -b full; set-buffer -b skipped yes");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto fired = queue.advance_one(server, &catalog);
    ASSERT_TRUE(fired && fired->outcome);
    ASSERT_TRUE(queue.waiting());
    ASSERT_TRUE(test::await_pane_pty_close(server, session->pane));
    const auto resumed = queue.advance_one(server, &catalog);
    ASSERT_TRUE(resumed);
    ASSERT_FALSE(resumed->outcome);
    EXPECT_EQ(resumed->outcome.error().code, TmuxErrorCode::closed);
    const auto retained = queue.advance_one(server, &catalog);
    ASSERT_TRUE(retained && retained->outcome && retained->hook);
    EXPECT_EQ(server.read_paste_buffer("retained-hook"), "yes");
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
}

/** @brief Moving a captured paste leaves one owner that rejects another server and admits its bytes
 * at most once. */
TEST(PanePaste, OwnershipPreventsWrongServerAndRepeatedAdmission) {
    Server server;
    Server other;
    const auto session = server.create_session("owner", "/bin/cat");
    const auto unrelated = other.create_session("unrelated", "/bin/cat");
    ASSERT_TRUE(session && unrelated);
    ASSERT_EQ(session->pane, unrelated->pane);
    ASSERT_TRUE(server.set_paste_buffer("selected", "selected-bytes"));
    auto prepared = PanePaste::prepare(server, session->pane, "selected");
    ASSERT_TRUE(prepared);
    auto paste = std::move(*prepared);
    const auto transferred = prepared->admit(server);
    ASSERT_FALSE(transferred);
    EXPECT_EQ(transferred.error().code, TmuxErrorCode::invalid_argument);
    const auto wrong_server = paste.admit(other);
    ASSERT_FALSE(wrong_server);
    EXPECT_EQ(wrong_server.error().code, TmuxErrorCode::wrong_server);
    EXPECT_FALSE(other.read_pane_text(unrelated->pane)->input_pending);
    ASSERT_TRUE(paste.admit(server));
    const auto repeated = paste.admit(server);
    ASSERT_FALSE(repeated);
    EXPECT_EQ(repeated.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Paste metadata codecs reject impossible flags, byte counts, revisions, and names. */
TEST(PasteBufferProtocol, SnapshotRejectsMalformedMetadata) {
    struct InvalidSnapshot {
        std::string_view name;
        std::uint32_t byte_count;
        std::uint16_t automatic;
        std::uint64_t revision;
    };
    const std::array invalid{
        InvalidSnapshot{"buffer0", 1, 2, 1},      InvalidSnapshot{"buffer0", 0, 1, 1},
        InvalidSnapshot{"buffer0", 262145, 1, 1}, InvalidSnapshot{"buffer0", 1, 1, 0},
        InvalidSnapshot{"invalid\n", 1, 1, 1},
    };
    for (const auto &snapshot : invalid) {
        protocol::native::NativePayloadWriter writer;
        writer.string(snapshot.name);
        writer.u32(snapshot.byte_count);
        writer.u16(snapshot.automatic);
        writer.u64(snapshot.revision);
        protocol::native::NativePayloadReader reader(writer.bytes);
        EXPECT_THROW((void)protocol::native::read_paste_buffer_snapshot(reader),
                     std::invalid_argument);
    }
    protocol::native::NativePayloadWriter writer;
    protocol::native::write_paste_buffer_snapshot(writer, {"named", 3, false, 1});
    protocol::native::NativePayloadReader reader(writer.bytes);
    const auto valid = protocol::native::read_paste_buffer_snapshot(reader);
    EXPECT_EQ(valid.name, "named");
    EXPECT_FALSE(valid.automatic);
    EXPECT_TRUE(reader.finished());
}
} // namespace tmux_cxx
