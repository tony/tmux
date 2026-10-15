#include "cli/action_catalog.hpp"
#include "cli/action_registry.hpp"
#include "cli/client_options.hpp"

#include <array>
#include <gtest/gtest.h>
#include <sstream>
#include <vector>

namespace tmux_cxx::cli {
namespace {
/** @brief Provide one test-only CLI action whose observable output proves typed invocation. */
struct EchoCliAction {
    /** @brief Own the text decoded from one CLI argument. */
    struct Request {
        std::string text; ///< Copied argument written by the test action.
    };
    static constexpr std::array<std::string_view, 1> aliases{"repeat"};  ///< Test-only alias.
    static constexpr ActionDescription description{"echo", {}, aliases}; ///< Test syntax.
    /** @brief Require one argument and copy it before invocation. */
    static Result<Request> read(std::span<const std::string_view> arguments) {
        if (arguments.size() != 1) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "echo requires one argument"});
        }
        return Request{std::string(arguments.front())};
    }
    /** @brief Write the decoded argument through the real CLI invocation boundary. */
    static Result<int> execute(ActionInvocation &invocation, Request request) {
        invocation.output << request.text << '\n';
        return 0;
    }
};

/** @brief Return a nonzero process status without turning it into an invocation error. */
struct StatusCliAction {
    /** @brief Represent this argument-free action. */
    struct Request {};
    static constexpr ActionDescription description{"status"}; ///< Test-only spelling.
    /** @brief Reject operands before returning the fixed process status. */
    static Result<Request> read(std::span<const std::string_view> arguments) {
        if (!arguments.empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "status accepts no arguments"});
        return Request{};
    }
    /** @brief Preserve the remote-style nonzero status as a successful invocation result. */
    static Result<int> execute(ActionInvocation &, Request) { return 23; }
};

/** @brief Expose the effective startup policy through registered default and alias dispatch. */
struct StartCliAction {
    using Request = StatusCliAction::Request; ///< Argument-free test request.
    static constexpr std::array<std::string_view, 1> aliases{"launch"}; ///< Startup alias.
    static constexpr ActionDescription description{
        "start", {}, aliases, true, ServerStartPolicy::if_absent}; ///< Startup-capable default.
    static constexpr auto read = StatusCliAction::read;            ///< Shared argument validation.
    /** @brief Report the policy that survives both caller and action authorization. */
    static Result<int> execute(ActionInvocation &invocation, Request) {
        invocation.output << (invocation.start_policy == ServerStartPolicy::if_absent
                                  ? "start\n"
                                  : "connect\n");
        return 0;
    }
};

/** @brief Reuse the policy witness through a deliberately connect-only action. */
struct ConnectOnlyCliAction {
    using Request = StartCliAction::Request;                 ///< Shared policy probe request.
    static constexpr ActionDescription description{"query"}; ///< No launch permission.
    static constexpr auto read = StartCliAction::read;       ///< Shared argument validation.
    static constexpr auto execute = StartCliAction::execute; ///< Shared policy observation.
};

/** @brief Reject an alias conflict after an earlier candidate alias without retaining either. */
struct ConflictingAliasesCliAction {
    using Request = EchoCliAction::Request; ///< Shared test request.
    static constexpr std::array<std::string_view, 2> aliases{"fresh", "echo"}; ///< Late conflict.
    static constexpr ActionDescription description{"rejected", {}, aliases};   ///< Invalid aliases.
    static constexpr auto read = EchoCliAction::read;       ///< Shared argument validation.
    static constexpr auto execute = EchoCliAction::execute; ///< Shared test execution.
};

/** @brief Reject a second default without retaining its canonical spelling or alias. */
struct SecondDefaultCliAction {
    using Request = StartCliAction::Request; ///< Shared policy probe request.
    static constexpr std::array<std::string_view, 1> aliases{"other"}; ///< Rejected alias.
    static constexpr ActionDescription description{
        "another", {}, aliases, true};                       ///< Second default.
    static constexpr auto read = StartCliAction::read;       ///< Shared argument validation.
    static constexpr auto execute = StartCliAction::execute; ///< Shared test execution.
};

/** @brief Reject empty aliases before registering their otherwise valid canonical spelling. */
struct EmptyAliasCliAction {
    using Request = EchoCliAction::Request;                       ///< Shared test request.
    static constexpr std::array<std::string_view, 1> aliases{""}; ///< Invalid alias.
    static constexpr ActionDescription description{
        "empty-alias", {}, aliases};                        ///< Invalid spelling.
    static constexpr auto read = EchoCliAction::read;       ///< Shared argument validation.
    static constexpr auto execute = EchoCliAction::execute; ///< Shared test execution.
};
} // namespace

/** @brief A registered CLI action owns parsing and execution without a process-entry branch. */
TEST(CliActionRegistry, RegisteredActionOwnsParsingAndExecution) {
    ActionRegistry registry;
    ASSERT_TRUE(registry.add<EchoCliAction>());
    auto actions = std::move(registry).freeze();
    ASSERT_TRUE(actions);
    std::ostringstream output;
    ActionInvocation invocation{{"/unused-by-echo"}, output};
    const std::array<std::string_view, 2> arguments{"echo", "literal"};
    const auto status = actions->invoke(invocation, arguments);
    ASSERT_TRUE(status);
    EXPECT_EQ(*status, 0);
    EXPECT_EQ(output.str(), "literal\n");
}

/** @brief A nonzero remote exit status reaches the caller without an extra generic error. */
TEST(CliActionRegistry, RegisteredActionPreservesNonzeroStatus) {
    ActionRegistry registry;
    ASSERT_TRUE(registry.add<StatusCliAction>());
    auto actions = std::move(registry).freeze();
    ASSERT_TRUE(actions);
    std::ostringstream output;
    ActionInvocation invocation{{"/unused-by-status"}, output};
    const std::array<std::string_view, 1> arguments{"status"};
    const auto status = actions->invoke(invocation, arguments);
    ASSERT_TRUE(status);
    EXPECT_EQ(*status, 23);
    EXPECT_TRUE(output.str().empty());
}

/** @brief Duplicate, late, and unknown CLI actions fail without invoking an adapter. */
TEST(CliActionRegistry, ConsumedRegistryAndCatalogRejectInvalidUse) {
    ActionRegistry registry;
    ASSERT_TRUE(registry.add<EchoCliAction>());
    EXPECT_FALSE(registry.add<EchoCliAction>());
    auto actions = std::move(registry).freeze();
    ASSERT_TRUE(actions);
    EXPECT_FALSE(registry.add<EchoCliAction>());
    std::ostringstream output;
    ActionInvocation invocation{{"/unused-by-unknown-action"}, output};
    const std::array<std::string_view, 1> arguments{"missing"};
    const auto missing = actions->invoke(invocation, arguments);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(output.str().empty());
    const auto no_default = actions->invoke(invocation, {});
    ASSERT_FALSE(no_default);
    EXPECT_EQ(no_default.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Defaults and aliases preserve typed dispatch while intersecting launch authorization. */
TEST(CliActionRegistry, DefaultAndAliasesRestrictStartupPolicy) {
    ActionRegistry registry;
    ASSERT_TRUE(registry.add<StartCliAction>());
    ASSERT_TRUE(registry.add<ConnectOnlyCliAction>());
    auto actions = std::move(registry).freeze();
    ASSERT_TRUE(actions);
    std::ostringstream output;
    ActionInvocation invocation{{"/unused-by-policy"}, output};
    ASSERT_TRUE(actions->invoke(invocation, {}));
    EXPECT_EQ(output.str(), "connect\n");
    invocation.start_policy = ServerStartPolicy::if_absent;
    const std::array<std::string_view, 1> alias{"launch"};
    ASSERT_TRUE(actions->invoke(invocation, alias));
    const std::array<std::string_view, 1> query{"query"};
    ASSERT_TRUE(actions->invoke(invocation, query));
    ASSERT_TRUE(actions->invoke(invocation, {}));
    EXPECT_EQ(output.str(), "connect\nstart\nconnect\nstart\n");
    EXPECT_EQ(invocation.start_policy, ServerStartPolicy::if_absent);
    std::ostringstream usage;
    ASSERT_TRUE(actions->write_usage(usage, "tool "));
    EXPECT_EQ(usage.str(), "tool query\ntool start\n");
}

/** @brief Invalid alias and default registrations leave every prior action usable and unchanged. */
TEST(CliActionRegistry, RejectsAliasesAndDefaultsAtomically) {
    ActionRegistry registry;
    ASSERT_TRUE(registry.add<EchoCliAction>());
    ASSERT_TRUE(registry.add<StartCliAction>());
    EXPECT_FALSE(registry.add<ConflictingAliasesCliAction>());
    EXPECT_FALSE(registry.add<SecondDefaultCliAction>());
    EXPECT_FALSE(registry.add<EmptyAliasCliAction>());
    auto actions = std::move(registry).freeze();
    ASSERT_TRUE(actions);
    std::ostringstream output;
    ActionInvocation invocation{{"/unused-by-invalid-registration"}, output};
    for (const auto spelling : {"rejected", "fresh", "another", "other", "empty-alias"}) {
        const std::array<std::string_view, 1> arguments{spelling};
        EXPECT_FALSE(actions->invoke(invocation, arguments));
    }
    const std::array<std::string_view, 2> echo{"repeat", "retained"};
    ASSERT_TRUE(actions->invoke(invocation, echo));
    ASSERT_TRUE(actions->invoke(invocation, {}));
    EXPECT_EQ(output.str(), "retained\nconnect\n");
}

/** @brief The production catalog delegates session CLI syntax to its registered action adapters.
 */
TEST(CliActionCatalog, SessionActionsRejectSyntaxBeforeConnecting) {
    auto actions = build_action_catalog();
    ASSERT_TRUE(actions);
    std::ostringstream usage;
    ASSERT_TRUE(actions->write_usage(usage, "tmux-cxx --socket PATH "));
    EXPECT_EQ(usage.str(), "tmux-cxx --socket PATH attach-session [-t TARGET]\n"
                           "tmux-cxx --socket PATH create NAME [COMMAND]\n"
                           "tmux-cxx --socket PATH list\n"
                           "tmux-cxx --socket PATH new-session [-d] [-s NAME] [COMMAND]\n");
    std::ostringstream output;
    ActionInvocation invocation{{"/must-not-be-contacted"}, output};

    const std::array<std::string_view, 2> incomplete_attach{"attach", "-t"};
    const auto attach_failure = actions->invoke(invocation, incomplete_attach);
    ASSERT_FALSE(attach_failure);
    EXPECT_EQ(attach_failure.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(attach_failure.error().operation, "attach-session");

    const std::array<std::string_view, 2> incomplete_new{"new", "-s"};
    const auto new_failure = actions->invoke(invocation, incomplete_new);
    ASSERT_FALSE(new_failure);
    EXPECT_EQ(new_failure.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(new_failure.error().operation, "new-session");

    const std::array<std::string_view, 1> incomplete_create{"create"};
    const auto create_failure = actions->invoke(invocation, incomplete_create);
    ASSERT_FALSE(create_failure);
    EXPECT_EQ(create_failure.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(create_failure.error().operation, "create");

    const std::array<std::string_view, 2> excessive_list{"list", "unexpected"};
    const auto list_failure = actions->invoke(invocation, excessive_list);
    ASSERT_FALSE(list_failure);
    EXPECT_EQ(list_failure.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_EQ(list_failure.error().operation, "list");
    EXPECT_TRUE(output.str().empty());
}

/** @brief Client options retain an explicit endpoint and leave action operands untouched. */
TEST(CliClientOptions, ModernProfileDefaultsWithoutConsumingActionOperands) {
    const std::array<std::string_view, 5> arguments{"--socket", "/unused-client-endpoint", "create",
                                                    "name", "--profile"};
    const auto options = read_client_options(arguments);
    ASSERT_TRUE(options);
    EXPECT_EQ(options->endpoint.socket_path, "/unused-client-endpoint");
    EXPECT_EQ(options->endpoint.origin, ServerEndpointOrigin::explicit_path);
    EXPECT_EQ(options->start_policy, ServerStartPolicy::if_absent);
    EXPECT_EQ(options->profile.name, protocol::tmux::modern_profile.name);
    EXPECT_EQ((std::vector<std::string_view>{options->arguments.begin(), options->arguments.end()}),
              (std::vector<std::string_view>{"create", "name", "--profile"}));
}

/** @brief Empty action operands retain registered-default dispatch and private endpoint selection.
 */
TEST(CliClientOptions, SupportsDefaultActionAndConnectOnlyOverride) {
    const auto defaults = read_client_options({});
    ASSERT_TRUE(defaults);
    EXPECT_EQ(defaults->endpoint.origin, ServerEndpointOrigin::default_path);
    EXPECT_TRUE(defaults->endpoint.socket_path.ends_with("/default"));
    EXPECT_TRUE(defaults->arguments.empty());
    for (const auto spelling : {"-N", "--no-start-server"}) {
        const std::array<std::string_view, 3> arguments{spelling, "--socket",
                                                        "/unused-connect-only-endpoint"};
        const auto options = read_client_options(arguments);
        ASSERT_TRUE(options);
        EXPECT_EQ(options->start_policy, ServerStartPolicy::never);
        EXPECT_TRUE(options->arguments.empty());
    }
}

/** @brief Canonical profile names select framing before the action without inferring releases. */
TEST(CliClientOptions, SelectsEitherDeclaredProfileBeforeAction) {
    for (const auto &profile : {protocol::tmux::legacy_profile, protocol::tmux::modern_profile}) {
        const std::array<std::string_view, 7> arguments{
            "--profile", profile.name, "--socket", "/unused-client-endpoint", "attach", "-t", "$1"};
        const auto options = read_client_options(arguments);
        ASSERT_TRUE(options);
        EXPECT_EQ(options->profile.name, profile.name);
        EXPECT_EQ(options->profile.layout, profile.layout);
        ASSERT_EQ(options->arguments.size(), 3);
        EXPECT_EQ(options->arguments.front(), "attach");
    }
}

/** @brief Invalid leading options fail without constructing either transport role. */
TEST(CliClientOptions, RejectsMissingUnknownOrRepeatedOptions) {
    const std::vector<std::vector<std::string_view>> invalid{
        {"--socket"},
        {"--socket", "", "list"},
        {"--socket", "/unused-client-endpoint", "--profile"},
        {"--socket", "/unused-client-endpoint", "--profile", "8", "attach", "-t", "$1"},
        {"--socket", "/unused-client-endpoint", "--unknown", "value", "list"},
        {"--socket", "/one", "--socket", "/two", "list"},
        {"--socket", "/unused-client-endpoint", "--profile", protocol::tmux::modern_profile.name,
         "--profile", protocol::tmux::legacy_profile.name, "list"}};
    for (const auto &arguments : invalid) {
        const auto options = read_client_options(arguments);
        ASSERT_FALSE(options);
        EXPECT_EQ(options.error().code, TmuxErrorCode::invalid_argument);
    }
}
} // namespace tmux_cxx::cli
