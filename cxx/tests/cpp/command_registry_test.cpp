#include "client/client_action_catalog.hpp"
#include "client/operations/open_client_prompt.hpp"
#include "client/operations/request_client_detach.hpp"
#include "client/register_commands.hpp"
#include "client/register_operations.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_registry.hpp"
#include "commands/set_option_command.hpp"
#include "commands/tmux_format.hpp"
#include "hook/hook_invocation.hpp"
#include "pane/register_commands.hpp"
#include "pane/register_operations.hpp"
#include "paste_buffer/register_commands.hpp"
#include "paste_buffer/register_operations.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/create_session_command.hpp"
#include "session/operations/list_sessions_command.hpp"
#include "session/register_commands.hpp"
#include "session/register_operations.hpp"
#include "window/operations/new_window_command.hpp"
#include "window/operations/select_layout_command.hpp"
#include "window/register_operations.hpp"
#include "window_link/register_operations.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <optional>

namespace tmux_cxx {
/** @brief Preserve repeated flag values and literal positionals while exposing only present hook
 * fields. */
TEST(CommandArguments, RetainsParsedValuesForHookFormats) {
    static constexpr std::array flags{
        commands::CommandFlag{'b', commands::CommandFlagArgument::required},
        commands::CommandFlag{'z', commands::CommandFlagArgument::none},
        commands::CommandFlag{'a', commands::CommandFlagArgument::none}};
    const std::vector<std::string> input{"-zabfirst", "-aa", "-b", "last value", "one", "-literal"};
    const auto parsed = commands::CommandArguments::parse({flags, 2, 2}, input);
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->display(), "-aaaz -b first -b \"last value\" one -literal");
    commands::TmuxFormatContext context;
    context.hook = std::make_shared<const HookInvocation>(HookInvocation{
        {"after-example", HookScope::session},
        CommandHookSubject{"example", std::make_shared<const commands::CommandArguments>(*parsed)},
        std::nullopt});
    const auto format = commands::TmuxFormat::compile(
        "#{hook_flag_a}|#{hook_flag_a_0}|#{hook_flag_b}|#{hook_flag_b_0}|#{hook_flag_b_1}|"
        "#{hook_flag_b_2}|#{hook_argument_0}|#{hook_argument_1}|#{hook_argument_01}|"
        "#{hook_argument_9999999999999999999999999}|#{hook_flag_b_00}");
    ASSERT_TRUE(format);
    const auto expanded = format->expand(context);
    ASSERT_TRUE(expanded);
    EXPECT_EQ(*expanded, "1||last value|first|last value||one|-literal|||");
    const auto fields = commands::TmuxFormat::fields(context);
    EXPECT_TRUE(std::ranges::is_sorted(fields, {}, &decltype(fields)::value_type::first));
    for (const auto &[name, value] : fields) {
        const auto expression = commands::TmuxFormat::compile("#{" + name + "}");
        ASSERT_TRUE(expression);
        const auto read = expression->expand(context);
        ASSERT_TRUE(read);
        EXPECT_EQ(*read, commands::format_value_text(value));
    }
}

/** @brief Reject unsupported syntax and oversized inputs while preserving empty values and --
 * positionals. */
TEST(CommandArguments, RejectsInvalidInputsBeforeEffects) {
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    for (const auto &input : std::vector<std::vector<std::string>>{
             {"-x", "name"},
             {"-t", "target"},
             {"-t", "target", "one", "two"},
             {"-t", std::string(commands::command_group_byte_limit, 'x'), "name"},
             std::vector<std::string>(commands::command_group_argument_limit + 1, "")}) {
        const auto parsed = commands::CommandArguments::parse({flags, 1, 1}, input);
        ASSERT_FALSE(parsed);
        EXPECT_EQ(parsed.error().code, TmuxErrorCode::invalid_argument);
    }
    const auto missing =
        commands::CommandArguments::parse({flags, 1, 1}, std::vector<std::string>{"-t"});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_NE(missing.error().message.find("-t"), std::string::npos);
    const auto parsed = commands::CommandArguments::parse(
        {flags, 1, 1}, std::vector<std::string>{"-t", "", "--", "-literal"});
    ASSERT_TRUE(parsed);
    ASSERT_TRUE(parsed->value('t'));
    EXPECT_EQ(*parsed->value('t'), "");
    EXPECT_EQ(parsed->display(), "-t '' -literal");
}

/** @brief Preserve canonical identity and exact arguments after parser, catalog, and definition
 * destruction. */
TEST(CommandRegistry, PreparedArgumentsOutliveTheirDefinition) {
    const std::string value = "one ; 'two' \\\\ $HOME\n";
    const std::vector<std::string> expected{"-b", "retained", value};
    std::optional<commands::CommandDefinition> definition;
    std::optional<commands::PreparedCommand> prepared;
    {
        const auto catalogs = build_server_api_catalogs();
        ASSERT_TRUE(catalogs);
        std::vector<std::string> arguments{"setb", "-b", "retained", value};
        auto parsed = catalogs->stock_commands.define(arguments);
        ASSERT_TRUE(parsed);
        definition.emplace(std::move(*parsed));
        arguments.back() = "changed after parsing";
        arguments.clear();
        EXPECT_EQ(definition->name(), "set-buffer");
        EXPECT_EQ(std::vector(definition->arguments().begin(), definition->arguments().end()),
                  expected);
        prepared.emplace(definition->prepare());
    }
    definition.reset();
    EXPECT_EQ(prepared->name(), "set-buffer");
    EXPECT_EQ(std::vector(prepared->arguments().begin(), prepared->arguments().end()), expected);
    Server server;
    commands::CommandContext context;
    commands::CommandInvocation invocation{server, context};
    ASSERT_TRUE(prepared->execute(invocation));
    const auto retained = server.read_paste_buffer("retained");
    ASSERT_TRUE(retained);
    EXPECT_EQ(*retained, value);
}

namespace {
/** @brief Exercise client-action dependency validation independently of command execution. */
struct ClientActionDependencyCommand : ListSessionsCommand {
    static constexpr std::array actions{OpenClientPrompt::description.id};
    ///< Real linked action whose availability must be checked before catalog publication.
    static constexpr commands::CommandDescription description{
        .name = "action-dependency",
        .syntax = "action-dependency",
        .aliases = {},
        .operations = {},
        .client_actions = actions,
        .arguments = ListSessionsCommand::description.arguments};
    ///< Registration fixture; inherited command execution is not exercised here.
};

/** @brief Supply a malformed action identity without introducing an alternate implementation. */
struct UnnamedClientAction : OpenClientPrompt {
    static constexpr ClientActionDescription description{{}, ClientActionEffect::prompt};
    ///< Invalid metadata rejected during immutable catalog construction.
};
/** @brief Reject unknown action effects without widening validation to arbitrary enum values. */
struct UnknownClientActionEffect : OpenClientPrompt {
    static constexpr ClientActionDescription description{{"client.unknown_effect"},
                                                         static_cast<ClientActionEffect>(255)};
    ///< Deliberately invalid metadata supplied only to catalog validation.
};
/** @brief Supply unfamiliar command metadata that must survive canonical and alias registration.
 */
struct CatalogMetadataCommand : ListSessionsCommand {
    static constexpr std::array aliases{std::string_view{"catalog-alias"}};
    ///< Alternate spelling sharing one canonical support description.
    static constexpr std::array notes{std::string_view{"catalog-owned support note"}};
    ///< Distinctive entity-owned fact absent from central protocol policy.
    /** @brief Preserve query behavior while declaring independent discovery metadata. */
    static constexpr auto description =
        /** @brief Own canonical syntax and borrowed immutable notes beside the request. */
        [] {
            auto copied = ListSessionsCommand::description;
            copied.name = "catalog-probe";
            copied.aliases = aliases;
            copied.syntax = "catalog-probe";
            copied.notes = notes;
            return copied;
        }();
};

/** @brief Reject incomplete support metadata without reserving the valid command's spelling. */
template <bool MissingSyntax> struct IncompleteMetadataCommand : CatalogMetadataCommand {
    static constexpr std::array empty_note{std::string_view{}};
    ///< An explicitly empty note differs from a valid empty note list.
    /** @brief Vary one support requirement while retaining otherwise valid registration metadata.
     */
    static constexpr auto description =
        /** @brief Remove syntax or supply an empty note for controlled registration rejection. */
        [] {
            auto copied = CatalogMetadataCommand::description;
            if constexpr (MissingSyntax)
                copied.syntax = {};
            else
                copied.notes = empty_note;
            return copied;
        }();
};

/** @brief Copy the registered default's policy under a distinct spelling and no aliases. */
struct AlternateDefaultCommand : CreateSessionCommand {
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No spelling collisions.
    /** @brief Retain default selection while varying only the fixture's public spelling. */
    static constexpr auto description =
        /** @brief Copy inherited metadata without borrowing the overridden description. */
        [] {
            auto copied = CreateSessionCommand::description;
            copied.name = "alternate-default";
            copied.syntax = "alternate-default [-d] [-s session-name] [shell-command]";
            copied.aliases = aliases;
            return copied;
        }();
};
/** @brief Reuse the rejected default's spelling for an ordinary nondefault query. */
struct NonDefaultAlternative : ListSessionsCommand {
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spellings.
    static constexpr commands::CommandDescription description{
        .name = "alternate-default",
        .syntax = "alternate-default",
        .aliases = aliases,
        .operations = ListSessionsCommand::operations,
        .output = commands::CommandOutput::printed,
        .arguments = ListSessionsCommand::description.arguments};
    ///< Independent nondefault registration with the inherited typed reader's syntax.
};

/** @brief Supply request-dependent attachment metadata without catalog-specific branches. */
struct ConditionalAttachmentCommand {
    /** @brief Retain the requested transition before group admission. */
    struct Request {
        bool attached; ///< Requested delivery transition.
    };
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate spelling.
    static constexpr std::array operations{ListSessions::description.id}; ///< Required operation.
    static constexpr commands::CommandDescription description{
        "conditional-attachment", "conditional-attachment attach|detach", aliases,
        operations}; ///< Static registration contract.
    /** @brief Parse one fixture delivery choice without touching a server. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (arguments.size() != 1 || (arguments[0] != "attach" && arguments[0] != "detach"))
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "delivery required"});
        return Request{arguments[0] == "attach"};
    }
    /** @brief Describe the parsed request's attachment effect before group admission. */
    static commands::ClientContinuation continuation(const Request &request) {
        return request.attached ? commands::ClientContinuation::attached
                                : commands::ClientContinuation::unchanged;
    }
    /** @brief Preserve the fixture's selected transition without domain effects. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &,
                                                    Request request) {
        return commands::CommandOutcome{"", continuation(request)};
    }
};
/** @brief Reuse valid command syntax with an undeclared attachment transition. */
struct UnknownCommandContinuation : CreateSessionCommand {
    static constexpr commands::CommandDescription description{
        .name = "new-session",
        .syntax = CreateSessionCommand::description.syntax,
        .aliases = CreateSessionCommand::aliases,
        .operations = CreateSessionCommand::operations,
        .continuation = static_cast<commands::ClientContinuation>(255),
        .arguments = CreateSessionCommand::description.arguments};
    ///< Controlled invalid delivery metadata with valid argument declarations.
};
/** @brief Reuse valid command syntax with an undeclared output classification. */
struct UnknownCommandOutput : CreateSessionCommand {
    static constexpr commands::CommandDescription description{
        .name = "new-session",
        .syntax = CreateSessionCommand::description.syntax,
        .aliases = CreateSessionCommand::aliases,
        .operations = CreateSessionCommand::operations,
        .output = static_cast<commands::CommandOutput>(255),
        .arguments = CreateSessionCommand::description.arguments};
    ///< Controlled invalid output metadata with valid argument declarations.
};
} // namespace

/** @brief Require actual linked client actions while preserving native-only command registration.
 */
TEST(CommandRegistry, ValidatesClientActionDependencies) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto actions = ClientActionCatalog::from_actions<OpenClientPrompt, RequestClientDetach>();
    ASSERT_TRUE(actions);
    EXPECT_TRUE(actions->contains(OpenClientPrompt::description.id));
    EXPECT_TRUE(actions->contains(RequestClientDetach::description.id));
    EXPECT_FALSE(actions->contains(ClientActionId{"client.missing"}));
    EXPECT_FALSE((ClientActionCatalog::from_actions<OpenClientPrompt, OpenClientPrompt>()));
    EXPECT_FALSE(ClientActionCatalog::from_actions<UnnamedClientAction>());
    EXPECT_FALSE(ClientActionCatalog::from_actions<UnknownClientActionEffect>());
    commands::CommandRegistry absent;
    ASSERT_TRUE(absent.add<ClientActionDependencyCommand>());
    const auto rejected = std::move(absent).freeze(catalogs->native_operations);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    commands::CommandRegistry present;
    ASSERT_TRUE(present.add<ClientActionDependencyCommand>());
    ASSERT_TRUE(present.add<ListSessionsCommand>());
    const auto catalog = std::move(present).freeze(catalogs->native_operations, *actions);
    ASSERT_TRUE(catalog);
    const auto first = catalog->descriptions().front();
    EXPECT_TRUE(first.operations.empty());
    ASSERT_EQ(first.client_actions.size(), 1U);
    EXPECT_EQ(first.client_actions.front(), OpenClientPrompt::description.id);
}

/** @brief Canonical metadata survives freezing once while aliases retain the same execution
 * identity. */
TEST(CommandRegistry, CanonicalSupportSurvivesAliasLookup) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<ListSessionsCommand>());
    ASSERT_TRUE(registry.add<CatalogMetadataCommand>());
    const auto catalog = std::move(registry).freeze(catalogs->native_operations);
    ASSERT_TRUE(catalog);
    const auto descriptions = catalog->descriptions();
    ASSERT_EQ(descriptions.size(), 2U);
    EXPECT_EQ(descriptions[0].name, "catalog-probe");
    EXPECT_EQ(descriptions[1].name, "list-sessions");
    EXPECT_EQ(descriptions[0].syntax, "catalog-probe");
    ASSERT_EQ(descriptions[0].notes.size(), 1U);
    EXPECT_EQ(descriptions[0].notes.front(), "catalog-owned support note");
    const std::array arguments{std::string{"catalog-alias"}};
    const auto definition = catalog->define(arguments);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->name(), "catalog-probe");
    EXPECT_EQ(std::ranges::count(catalog->spellings(), "catalog-alias"), 1);
}

/** @brief Missing syntax and empty notes reject before names or aliases become reserved. */
TEST(CommandRegistry, IncompleteSupportDoesNotReserveSpellings) {
    /** @brief Check one malformed descriptor independently of another registration attempt. */
    const auto rejected_then_valid = []<class Command> {
        commands::CommandRegistry registry;
        const auto invalid = registry.add<Command>();
        ASSERT_FALSE(invalid);
        EXPECT_EQ(invalid.error().code, TmuxErrorCode::invalid_argument);
        EXPECT_TRUE(registry.add<CatalogMetadataCommand>());
    };
    rejected_then_valid.operator()<IncompleteMetadataCommand<true>>();
    rejected_then_valid.operator()<IncompleteMetadataCommand<false>>();
}

/** @brief Duplicate defaults reject atomically before reserving their command spellings. */
TEST(CommandRegistry, DuplicateDefaultRejectsWithoutReservingSpelling) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<CreateSessionCommand>());
    const auto duplicate = registry.add<AlternateDefaultCommand>();
    EXPECT_FALSE(duplicate);
    if (!duplicate)
        EXPECT_EQ(duplicate.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(registry.add<NonDefaultAlternative>());
    const auto catalog = std::move(registry).freeze(catalogs->native_operations);
    ASSERT_TRUE(catalog);
    const auto selected = catalog->default_definition();
    ASSERT_TRUE(selected);
    EXPECT_EQ(selected->name(), "new-session");
    EXPECT_EQ(selected->continuation(), commands::ClientContinuation::attached);
    EXPECT_FALSE(commands::CommandList::from_arguments(*catalog, {}));
}

/** @brief Typed request metadata governs group admission before any command executes. */
TEST(CommandRegistry, RequestContinuationControlsGroupAdmission) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<ConditionalAttachmentCommand>());
    ASSERT_TRUE(registry.add<ListSessionsCommand>());
    const auto catalog = std::move(registry).freeze(catalogs->native_operations);
    ASSERT_TRUE(catalog);
    EXPECT_FALSE(catalog->default_definition());
    const auto attached =
        commands::CommandList::from_control_text(*catalog, "conditional-attachment attach; ls");
    ASSERT_TRUE(attached);
    EXPECT_FALSE(attached->require_separate_printing_and_attachment());
    const auto detached =
        commands::CommandList::from_control_text(*catalog, "conditional-attachment detach; ls");
    ASSERT_TRUE(detached);
    EXPECT_TRUE(detached->require_separate_printing_and_attachment());
}

/** @brief Reject undeclared delivery metadata before reserving command names or aliases. */
TEST(CommandRegistry, UndeclaredDeliveryMetadataRejectsBeforeRegistration) {
    commands::CommandRegistry continuation_registry;
    const auto continuation = continuation_registry.add<UnknownCommandContinuation>();
    EXPECT_FALSE(continuation);
    if (!continuation)
        EXPECT_EQ(continuation.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(continuation_registry.add<CreateSessionCommand>());

    commands::CommandRegistry output_registry;
    const auto output = output_registry.add<UnknownCommandOutput>();
    EXPECT_FALSE(output);
    if (!output)
        EXPECT_EQ(output.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(output_registry.add<CreateSessionCommand>());
}

/** @brief Declared output rejects ordinary groups mixing printing and attachment before effects.
 */
TEST(CommandRegistry, PrintingAndAttachmentRejectBeforeEffects) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("preflight", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    const auto client_revision = server.clients().front().revision;
    const auto session_revision = server.sessions().front().revision;
    for (const auto &printed : std::vector<std::string>{"ls", "lsw", "lsp", "display -p marker"}) {
        const auto list = commands::CommandList::from_control_text(
            catalogs->stock_commands, "setb -b rejected before; attach -t preflight; " + printed);
        ASSERT_TRUE(list);
        const auto supported = list->require_separate_printing_and_attachment();
        ASSERT_FALSE(supported);
        EXPECT_EQ(supported.error().code, TmuxErrorCode::unsupported);
        EXPECT_FALSE(server.read_paste_buffer("rejected"));
        EXPECT_FALSE(server.clients().front().session);
        EXPECT_EQ(server.clients().front().revision, client_revision);
        EXPECT_EQ(server.sessions().front().revision, session_revision);
    }
    const auto supported = commands::CommandList::from_control_text(
        catalogs->stock_commands,
        "attach -t preflight; setb -b allowed after; wait-for preflight-gate");
    ASSERT_TRUE(supported);
    EXPECT_TRUE(supported->require_separate_printing_and_attachment());
    const auto preceding_output = commands::CommandList::from_control_text(
        catalogs->stock_commands, "ls; attach -t preflight");
    ASSERT_TRUE(preceding_output);
    EXPECT_FALSE(preceding_output->require_separate_printing_and_attachment());
    const std::vector<std::string> attach{"attach", "-t", "preflight"};
    const auto prepared = catalogs->stock_commands.prepare(attach);
    ASSERT_TRUE(prepared);
    EXPECT_EQ(prepared->continuation(), commands::ClientContinuation::attached);
    EXPECT_EQ(prepared->output(), commands::CommandOutput::none);
    const std::vector<std::string> print{"ls"};
    const auto printed = catalogs->stock_commands.prepare(print);
    ASSERT_TRUE(printed);
    EXPECT_EQ(printed->continuation(), commands::ClientContinuation::unchanged);
    EXPECT_EQ(printed->output(), commands::CommandOutput::printed);
    const auto attached_new =
        commands::CommandList::from_control_text(catalogs->stock_commands, "new -s admission; ls");
    ASSERT_TRUE(attached_new);
    EXPECT_FALSE(attached_new->require_separate_printing_and_attachment());
    const auto detached_new = commands::CommandList::from_control_text(catalogs->stock_commands,
                                                                       "new -d -s admission; ls");
    ASSERT_TRUE(detached_new);
    EXPECT_TRUE(detached_new->require_separate_printing_and_attachment());
}

/** @brief Option command publication requires both assignment operations and every hook-target
 * read prerequisite. */
TEST(CommandRegistry, SetOptionRequiresAssignmentsAndTargetReads) {
    using protocol::native::OperationId;
    for (const auto missing :
         {OperationId{}, SetSessionOption::description.id, SetWindowOption::description.id,
          ListClients::description.id, ListSessions::description.id,
          ListWindowLinks::description.id, ListPanes::description.id, ReadWindow::description.id}) {
        protocol::native::OperationRegistry operations;
        /** @brief Omit one prerequisite while retaining every other declared capability. */
        const auto add = [&]<class Operation>() {
            if (Operation::description.id != missing)
                ASSERT_TRUE(operations.add<Operation>());
        };
        add.template operator()<SetSessionOption>();
        add.template operator()<SetWindowOption>();
        add.template operator()<ListClients>();
        add.template operator()<ListSessions>();
        add.template operator()<ListWindowLinks>();
        add.template operator()<ListPanes>();
        add.template operator()<ReadWindow>();
        auto catalog = std::move(operations).freeze();
        ASSERT_TRUE(catalog);
        commands::CommandRegistry commands;
        ASSERT_TRUE(commands.add<SetOptionCommand>());
        EXPECT_EQ(std::move(commands).freeze(*catalog).has_value(), missing == OperationId{});
    }
}

/** @brief Repeated option flags preserve storage ownership; unsupported inputs leave values and
 * revisions unchanged. */
TEST(CommandRegistry, OptionAssignmentFlagsPreserveOwnersAndRevisions) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    ASSERT_TRUE(server.set_window_option(GlobalWindowOptions{}, "mode-keys", "emacs"));
    const auto session = server.create_session("option-command", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const std::vector<std::string> combined{"set", "-gw", "mode-keys", "vi"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, combined));
    EXPECT_EQ(server.window_options(GlobalWindowOptions{})->mode_keys, WindowModeKeys::vi);
    EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::vi);
    const std::vector<std::string> local{"set-option", "-wt", "option-command:0", "mode-keys",
                                         "emacs"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, local));
    EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::emacs);
    EXPECT_EQ(server.window_options(GlobalWindowOptions{})->mode_keys, WindowModeKeys::vi);
    const std::vector<std::string> separated{"setw", "-t",        "option-command:0",
                                             "--",   "mode-keys", "vi"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, separated));
    EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::vi);
    const std::vector<std::string> global_target{"set",    "-g", "-t", "option-command",
                                                 "prefix", "C-x"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, global_target));
    EXPECT_EQ(server.session_prefix_keys(session->id)->prefix, key_table::control_key('x'));
    const std::vector<std::string> repeated_global{"set", "-gg", "prefix", "C-a"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, repeated_global));
    EXPECT_EQ(server.session_prefix_keys(session->id)->prefix, key_table::control_key('a'));
    const std::vector<std::string> repeated_window{"set", "-gww", "mode-keys", "emacs"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, repeated_window));
    EXPECT_EQ(server.window_options(GlobalWindowOptions{})->mode_keys, WindowModeKeys::emacs);
    EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::vi);
    const std::vector<std::string> repeated_target{"set", "-tmissing:0", "-toption-command:0",
                                                   "mode-keys", "emacs"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, repeated_target));
    EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::emacs);
    const auto revision = server.window(session->window)->revision;
    const auto defaults = server.window_options(GlobalWindowOptions{});
    ASSERT_TRUE(defaults);
    for (const auto &arguments : std::vector<std::vector<std::string>>{
             {"set", "-tw", "option-command:0", "mode-keys", "vi"},
             {"set", "-wt", "option-command", "mode-keys", "vi"},
             {"set", "-gw", "prefix", "C-x"},
             {"setw", "-g", "prefix", "C-x"},
             {"set", "-g", "mode-keys", "unknown"},
             {"set", "-u", "-g", "mode-keys"},
             {"set", "-t"},
             {"set", "-g", "mode-keys"},
             {"set", "-g", "--", "mode-keys", "emacs", "extra"}}) {
        EXPECT_FALSE(catalogs->stock_commands.invoke(invocation, arguments));
        EXPECT_EQ(server.window(session->window)->revision, revision);
        EXPECT_EQ(server.window_mode_keys(session->window), WindowModeKeys::emacs);
        EXPECT_EQ(server.session_prefix_keys(session->id)->prefix, key_table::control_key('a'));
        const auto after = server.window_options(GlobalWindowOptions{});
        ASSERT_TRUE(after);
        EXPECT_EQ(after->mode_keys, defaults->mode_keys);
        EXPECT_EQ(after->revision, defaults->revision);
    }
}

/** @brief A composed command cannot start without every operation it may invoke. */
TEST(CommandRegistry, NewWindowRequiresCreationAndSelection) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<CreateWindow>());
    auto operation_catalog = std::move(operations).freeze();
    ASSERT_TRUE(operation_catalog);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<NewWindowCommand>());
    EXPECT_FALSE(std::move(commands).freeze(*operation_catalog));
}

/** @brief Named layout commands require their declared operation before catalog publication. */
TEST(CommandRegistry, SelectLayoutRequiresItsOperation) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<ListSessions>());
    const auto catalog = std::move(operations).freeze();
    ASSERT_TRUE(catalog);
    commands::CommandRegistry commands;
    ASSERT_TRUE(commands.add<SelectLayoutCommand>());
    EXPECT_FALSE(std::move(commands).freeze(*catalog));
}

/** @brief Window commands preserve detached creation and session-local selection of shared windows.
 */
TEST(CommandRegistry, WindowCommandsSelectSessionMemberships) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    ASSERT_TRUE(StockClientLifecycle::identify_command(
        server, *client,
        protocol::tmux::TmuxCompatibilityPolicy{}.assess(
            protocol::tmux::modern_profile,
            protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
            protocol::tmux::ConnectionMode::command)));
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};

    const std::vector<std::string> create{"new-window", "-d",     "-t",      "first:7",
                                          "-n",         "shared", "/bin/cat"};
    const auto created = catalogs->stock_commands.invoke(invocation, create);
    ASSERT_TRUE(created) << (created ? "" : created.error().message);
    const auto links = server.window_links(first->id);
    ASSERT_TRUE(links);
    ASSERT_EQ(links->size(), 2U);
    EXPECT_EQ(links->back().index, 7U);
    EXPECT_EQ(server.sessions().front().window, first->window);

    const std::vector<std::string> select{"selectw", "-t", "first:7"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, select));
    EXPECT_EQ(server.sessions().front().window, links->back().window);
    const auto shared = server.link_window(links->back().window, second->id, 4);
    ASSERT_TRUE(shared);
    EXPECT_EQ(server.sessions().back().window, second->window);

    const std::vector<std::string> select_shared{"select-window", "-t", "second:4"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, select_shared));
    const std::vector<std::string> select_original{"select-window", "-t", "first:0"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, select_original));
    const std::vector<std::string> rename{"renamew", "-t", "second:4", "tools:build.1"};
    const auto renamed = catalogs->stock_commands.invoke(invocation, rename);
    ASSERT_TRUE(renamed) << (renamed ? "" : renamed.error().message);
    EXPECT_EQ(server.window(links->back().window)->name, "tools:build.1");
    EXPECT_EQ(server.window(shared->window)->name, "tools:build.1");
    const std::vector<std::string> next{"next", "-t", "first"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, next));
    EXPECT_EQ(server.sessions().front().link, links->back().id);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, next));
    EXPECT_EQ(server.sessions().front().link, first->link);
    const std::vector<std::string> previous{"prev", "-t", "first"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, previous));
    EXPECT_EQ(server.sessions().front().link, links->back().id);
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, previous));
    EXPECT_EQ(server.sessions().front().window, first->window);
    EXPECT_EQ(server.sessions().back().window, shared->window);
}

/** @brief Stock aliases invoke registered operations and reject unsupported syntax before effects.
 */
TEST(CommandRegistry, AliasesAndValidationShareServerOperations) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(register_session_operations(operations));
    ASSERT_TRUE(register_client_operations(operations));
    ASSERT_TRUE(register_window_operations(operations));
    ASSERT_TRUE(register_window_link_operations(operations));
    ASSERT_TRUE(register_pane_operations(operations));
    auto operation_catalog = std::move(operations).freeze();
    ASSERT_TRUE(operation_catalog);
    commands::CommandRegistry command_registry;
    ASSERT_TRUE(register_session_commands(command_registry));
    ASSERT_TRUE(register_client_commands(command_registry));
    const auto actions = ClientActionCatalog::from_actions<OpenClientPrompt, RequestClientDetach>();
    ASSERT_TRUE(actions);
    auto command_catalog = std::move(command_registry).freeze(*operation_catalog, *actions);
    ASSERT_TRUE(command_catalog);
    Server server;
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    std::vector<std::string> create{"new-session", "-d", "-s", "registered", "exec cat"};
    ASSERT_TRUE(command_catalog->invoke(invocation, create));
    std::vector<std::string> rename{"rename", "-t", "registered", "next"};
    ASSERT_TRUE(command_catalog->invoke(invocation, rename));
    std::vector<std::string> list{"ls", "-F", "#{session_name}:#{pane_id}"};
    auto output = command_catalog->invoke(invocation, list);
    ASSERT_TRUE(output);
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*output);
    ASSERT_NE(outcome, nullptr);
    EXPECT_EQ(outcome->output, "next:%1\n");
    EXPECT_EQ(outcome->continuation, commands::ClientContinuation::unchanged);
    std::vector<std::string> invalid{"new-session", "-d", "-s", "another", "cat", "ignored"};
    EXPECT_FALSE(command_catalog->invoke(invocation, invalid));
    EXPECT_EQ(server.sessions().size(), 1);
    EXPECT_FALSE(command_registry.add<CreateSessionCommand>());
}

/** @brief Startup rejects a stock command whose native operation was not registered. */
TEST(CommandRegistry, MissingNativeOperationPreventsStartup) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<ListSessions>());
    auto operation_catalog = std::move(operations).freeze();
    ASSERT_TRUE(operation_catalog);
    commands::CommandRegistry command_registry;
    ASSERT_TRUE(register_session_commands(command_registry));
    EXPECT_FALSE(std::move(command_registry).freeze(*operation_catalog));
}

/** @brief Registered split-window syntax reaches SplitPane without command-specific server logic.
 */
TEST(CommandRegistry, SplitWindowUsesTypedPaneOperation) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(register_session_operations(operations));
    ASSERT_TRUE(register_pane_operations(operations));
    ASSERT_TRUE(register_client_operations(operations));
    ASSERT_TRUE(register_window_operations(operations));
    ASSERT_TRUE(register_window_link_operations(operations));
    auto operation_catalog = std::move(operations).freeze();
    ASSERT_TRUE(operation_catalog);
    commands::CommandRegistry command_registry;
    ASSERT_TRUE(register_session_commands(command_registry));
    ASSERT_TRUE(register_pane_commands(command_registry));
    auto command_catalog = std::move(command_registry).freeze(*operation_catalog);
    ASSERT_TRUE(command_catalog);
    Server server;
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    std::vector<std::string> create{"new-session", "-d", "-s", "split", "/bin/cat"};
    ASSERT_TRUE(command_catalog->invoke(invocation, create));
    std::vector<std::string> split{"splitw", "-h", "-t", "%1", "/bin/cat"};
    ASSERT_TRUE(command_catalog->invoke(invocation, split));
    const auto panes = server.panes(server.sessions().front().window);
    ASSERT_TRUE(panes);
    ASSERT_EQ(panes->size(), 2);
    EXPECT_EQ(panes->at(0).columns, 40U);
    EXPECT_EQ(panes->at(1).columns, 39U);
    std::vector<std::string> select{"selectp", "-t", "%1"};
    ASSERT_TRUE(command_catalog->invoke(invocation, select));
    const auto selected = server.panes(server.sessions().front().window);
    ASSERT_TRUE(selected);
    EXPECT_TRUE(selected->at(0).active);
    EXPECT_FALSE(selected->at(1).active);
    std::vector<std::string> unsupported{"split-window", "-P", "-t", "%1"};
    EXPECT_FALSE(command_catalog->invoke(invocation, unsupported));
    std::vector<std::string> invalid_select{"select-pane", "-L", "-t", "%2"};
    EXPECT_FALSE(command_catalog->invoke(invocation, invalid_select));
    EXPECT_EQ(server.panes(server.sessions().front().window)->size(), 2);
    EXPECT_EQ(server.window(server.sessions().front().window)->pane, PaneId{1});
    const std::vector<std::string> resize{"resizep", "-L", "-t", "%2", "5"};
    const auto resized = command_catalog->invoke(invocation, resize);
    ASSERT_TRUE(resized) << (resized ? "" : resized.error().message);
    EXPECT_EQ(server.panes(server.sessions().front().window)->at(1).columns, 44);
    EXPECT_EQ(server.window(server.sessions().front().window)->pane, PaneId{1});
    const auto revision = server.window(server.sessions().front().window)->revision;
    for (const auto &arguments :
         std::vector<std::vector<std::string>>{{"resize-pane", "-R", "-Z", "-t", "%1"},
                                               {"resize-pane", "-R", "-L", "-t", "%1"},
                                               {"resize-pane", "-R", "-t", "%1", "4294967296"},
                                               {"resize-pane", "-R", "-t", "%1", "2147483648"},
                                               {"resize-pane", "-R", "-t", "%1", "0"},
                                               {"resize-pane", "-R", "-t", "%1", "-1"},
                                               {"resize-pane", "-R", "-t", "%1", "5oops"}}) {
        EXPECT_FALSE(command_catalog->invoke(invocation, arguments));
        EXPECT_EQ(server.window(server.sessions().front().window)->revision, revision);
    }
}

/** @brief Named buffer commands share typed storage and reject unsupported flags before effects. */
TEST(CommandRegistry, PasteBufferCommandsUseTypedOperations) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(register_paste_buffer_operations(operations));
    ASSERT_TRUE(operations.add<ListClients>());
    ASSERT_TRUE(operations.add<ListSessions>());
    ASSERT_TRUE(operations.add<ListWindowLinks>());
    ASSERT_TRUE(operations.add<ListPanes>());
    ASSERT_TRUE(operations.add<ReadSessionWindowSelection>());
    auto operation_catalog = std::move(operations).freeze();
    ASSERT_TRUE(operation_catalog);
    commands::CommandRegistry command_registry;
    ASSERT_TRUE(register_paste_buffer_commands(command_registry));
    auto command_catalog = std::move(command_registry).freeze(*operation_catalog);
    ASSERT_TRUE(command_catalog);
    Server server;
    const auto session = server.create_session("paste-command", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};

    std::vector<std::string> set{"setb", "-b", "shared", "first\nsecond"};
    ASSERT_TRUE(command_catalog->invoke(invocation, set));
    std::vector<std::string> paste{"pasteb", "-t", "%1", "-b", "shared"};
    ASSERT_TRUE(command_catalog->invoke(invocation, paste));
    EXPECT_TRUE(server.read_pane_text(session->pane)->input_pending);
    EXPECT_EQ(server.read_paste_buffer("shared"), "first\nsecond");

    std::vector<std::string> unsupported{"paste-buffer", "-d", "-b", "shared", "-t", "%1"};
    EXPECT_FALSE(command_catalog->invoke(invocation, unsupported));
    EXPECT_EQ(server.read_paste_buffer("shared"), "first\nsecond");
    std::vector<std::string> remove{"deleteb", "-b", "shared"};
    ASSERT_TRUE(command_catalog->invoke(invocation, remove));
    EXPECT_FALSE(server.read_paste_buffer("shared"));
}
} // namespace tmux_cxx
