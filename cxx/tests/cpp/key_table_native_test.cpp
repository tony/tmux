#include "key_table/key_table_limits.hpp"
#include "key_table/key_table_native_codec.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>

namespace tmux_cxx {
namespace native = protocol::native;
namespace {
/** @brief Decode a complete key-table snapshot and reject trailing payload bytes. */
KeyTablesSnapshot decode_key_tables(const native::Bytes &bytes) {
    native::NativePayloadReader reader(bytes);
    auto snapshot = native::read_key_tables_snapshot(reader);
    reader.require_end();
    return snapshot;
}

/** @brief Encode test snapshots through the production writer without validating their contents. */
native::Bytes encode_key_tables(const KeyTablesSnapshot &snapshot) {
    native::NativePayloadWriter writer;
    native::write_key_tables_snapshot(writer, snapshot);
    return std::move(writer.bytes);
}

/** @brief Retain one complete native binding request before optional malformed suffixes. */
native::NativePayloadWriter
binding_request(std::string_view body = "setb -b key-result 'two words'") {
    native::NativePayloadWriter request;
    request.string("native-keys");
    request.string("x");
    request.string(body);
    return request;
}
} // namespace

/** @brief Native operations share runtime definitions and reject malformed requests before
 * replacement. */
TEST(KeyTableNative, RegisteredOperationsShareRuntimeState) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).native_operations;
    auto request = binding_request();
    request.u16(1);
    request.string("binding note");
    ASSERT_TRUE(catalog.invoke(native::OperationId{69}, server, request.bytes));
    const auto inspected = catalog.invoke(native::OperationId{72}, server, {});
    ASSERT_TRUE(inspected);
    const auto snapshot = decode_key_tables(std::get<native::Bytes>(*inspected));
    EXPECT_EQ(snapshot.server_instance, server.server_instance());
    const auto table = std::ranges::find(snapshot.tables, "native-keys", &KeyTableSnapshot::name);
    ASSERT_NE(table, snapshot.tables.end());
    ASSERT_EQ(table->bindings.size(), 1U);
    EXPECT_EQ(table->bindings[0].key, "x");
    EXPECT_EQ(table->bindings[0].note, "binding note");
    ASSERT_EQ(table->bindings[0].commands.size(), 1U);
    EXPECT_EQ(table->bindings[0].commands[0].name, "set-buffer");
    EXPECT_EQ(table->bindings[0].commands[0].arguments.back(), "two words");

    request = binding_request("missing-command");
    request.u16(0);
    const auto unknown = catalog.invoke(native::OperationId{69}, server, request.bytes);
    ASSERT_FALSE(unknown);
    EXPECT_EQ(unknown.error().code, TmuxErrorCode::invalid_argument);
    for (const auto malformed_presence : {false, true}) {
        request = binding_request("set-buffer -b key-result changed");
        request.u16(malformed_presence ? 2 : 0);
        if (!malformed_presence)
            request.u16(0);
        const auto rejected = catalog.invoke(native::OperationId{69}, server, request.bytes);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::protocol);
    }
    const auto unchanged = server.key_tables();
    ASSERT_TRUE(unchanged);
    EXPECT_EQ(encode_key_tables(*unchanged), encode_key_tables(snapshot));

    const auto session = server.create_session("native-keys", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    request.bytes.clear();
    request.u64(terminal->client.value);
    request.string("native-keys");
    ASSERT_TRUE(catalog.invoke(native::OperationId{73}, server, request.bytes));
    request.bytes.clear();
    request.string("native-keys");
    request.string("x");
    auto removed = catalog.invoke(native::OperationId{70}, server, request.bytes);
    ASSERT_TRUE(removed);
    native::NativePayloadReader removed_value(std::get<native::Bytes>(*removed));
    EXPECT_EQ(removed_value.u16(), 1U);
    EXPECT_TRUE(removed_value.finished());
    ASSERT_TRUE(server.bind_key("native-keys", "x", "set-buffer -b key-result recreated"));
    request.bytes.clear();
    request.string("native-keys");
    removed = catalog.invoke(native::OperationId{71}, server, request.bytes);
    ASSERT_TRUE(removed);
    native::NativePayloadReader table_removed(std::get<native::Bytes>(*removed));
    EXPECT_EQ(table_removed.u16(), 1U);
    EXPECT_TRUE(table_removed.finished());
}

/** @brief Copied tables preserve optional notes and arbitrary command bytes while rejecting
 * truncation and invalid definitions. */
TEST(KeyTableNative, SnapshotBytesAndMalformedDefinitions) {
    const KeyTablesSnapshot original{
        "server",
        {{"custom",
          {{"a", std::nullopt, {{"set-buffer", {"first"}}}},
           {"b", "", {{"set-buffer", {"", std::string{"\xff\0", 2}}}}}}},
         {"empty", {}}}};
    const auto bytes = encode_key_tables(original);
    const auto copied = decode_key_tables(bytes);
    EXPECT_EQ(encode_key_tables(copied), bytes);
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        const native::Bytes truncated(bytes.begin(),
                                      bytes.begin() + static_cast<std::ptrdiff_t>(length));
        EXPECT_THROW(decode_key_tables(truncated), std::invalid_argument);
    }
    auto trailing = bytes;
    trailing.push_back(0);
    EXPECT_THROW(decode_key_tables(trailing), std::invalid_argument);
    for (const auto failure : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}) {
        auto malformed = original;
        auto &binding = malformed.tables[0].bindings[1];
        switch (failure) {
        case 0:
            malformed.server_instance.clear();
            break;
        case 1:
            malformed.tables[1].name = "custom";
            break;
        case 2:
            malformed.tables[0].name.assign(key_table::maximum_table_name_bytes + 1, 'x');
            break;
        case 3:
            binding.key = "a";
            break;
        case 4:
            binding.key = "not-a-key";
            break;
        case 5:
            binding.note = std::string(key_table::maximum_note_bytes + 1, 'x');
            break;
        case 6:
            binding.note = std::string{"\xff", 1};
            break;
        case 7:
            binding.commands[0].name = std::string{"bad\0name", 8};
            break;
        case 8:
            binding.commands[0].arguments.assign(1000, "");
            break;
        case 9:
            binding.commands[0].arguments = {std::string(key_table::maximum_retained_bytes, 'x')};
            break;
        case 10:
            malformed.tables.resize(key_table::maximum_tables + 1);
            break;
        case 11:
            binding.commands.clear();
            break;
        }
        EXPECT_THROW(decode_key_tables(encode_key_tables(malformed)), std::invalid_argument)
            << failure;
    }
}

/** @brief Wire counts and presence flags cannot bypass bounded snapshot allocation. */
TEST(KeyTableNative, RejectsUntrustedCountsAndPresence) {
    native::NativePayloadWriter writer;
    writer.string("server");
    writer.u32(std::numeric_limits<std::uint32_t>::max());
    EXPECT_THROW(decode_key_tables(writer.bytes), std::invalid_argument);
    writer.bytes.clear();
    writer.string("server");
    writer.u32(1);
    writer.string("custom");
    writer.u32(std::numeric_limits<std::uint32_t>::max());
    EXPECT_THROW(decode_key_tables(writer.bytes), std::invalid_argument);
    writer.bytes.clear();
    writer.string("server");
    writer.u32(1);
    writer.string("custom");
    writer.u32(1);
    writer.string("a");
    writer.u16(2);
    writer.u32(0);
    EXPECT_THROW(decode_key_tables(writer.bytes), std::invalid_argument);
}
} // namespace tmux_cxx
