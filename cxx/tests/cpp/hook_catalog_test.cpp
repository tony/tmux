#include "hook/hook_catalog.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>

namespace tmux_cxx {
namespace {
/** @brief Publish one hook when several commands declare the same name and inheritance scope. */
TEST(HookCatalog, CoalescesIdenticalCommandDeclarations) {
    constexpr std::array selection{HookDescription{"after-select-window", HookScope::session}};
    const auto catalog = HookCatalog::from_definitions({selection, selection, selection});
    ASSERT_TRUE(catalog);
    ASSERT_EQ(catalog->descriptions().size(), 1);
    EXPECT_EQ(catalog->descriptions().front().name, "after-select-window");
    EXPECT_EQ(catalog->descriptions().front().scope, HookScope::session);
}

/** @brief Reject conflicting owner contributions before a hook name can select the wrong scope. */
TEST(HookCatalog, RejectsConflictingScopesAcrossContributions) {
    constexpr std::array session{HookDescription{"session-renamed", HookScope::session}};
    constexpr std::array conflicting{HookDescription{"session-renamed", HookScope::window}};
    const auto catalog = HookCatalog::from_definitions({session, conflicting});
    ASSERT_FALSE(catalog);
    EXPECT_EQ(catalog.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Reject malformed declarations instead of admitting names that cannot be assigned safely.
 */
TEST(HookCatalog, RejectsInvalidNamesAndScopes) {
    for (const auto name : {std::string_view{}, std::string_view{"bad hook"},
                            std::string_view{"bad\0hook", 8}, std::string_view{"@custom"}}) {
        const std::array definitions{HookDescription{name, HookScope::session}};
        EXPECT_FALSE(HookCatalog::from_definitions({definitions}));
    }
    const std::string oversized(hook_name_byte_limit + 1, 'h');
    const std::array long_name{HookDescription{oversized, HookScope::session}};
    EXPECT_FALSE(HookCatalog::from_definitions({long_name}));
    constexpr std::array invalid_scope{
        HookDescription{"session-renamed", std::bit_cast<HookScope>(std::uint8_t{255})}};
    EXPECT_FALSE(HookCatalog::from_definitions({invalid_scope}));
}

/** @brief Keep copied declarations usable after their contributing arrays leave scope. */
TEST(HookCatalog, OwnsDeclarationsAndRequiresExactNames) {
    HookCatalog catalog;
    {
        const std::array definitions{HookDescription{"session-renamed", HookScope::session},
                                     HookDescription{"window-renamed", HookScope::window},
                                     HookDescription{"pane-mode-changed", HookScope::pane}};
        auto prepared = HookCatalog::from_definitions({definitions});
        ASSERT_TRUE(prepared);
        catalog = std::move(*prepared);
    }
    ASSERT_NE(catalog.find("session-renamed"), nullptr);
    EXPECT_EQ(catalog.find("session-renamed")->scope, HookScope::session);
    ASSERT_NE(catalog.find("window-renamed"), nullptr);
    EXPECT_EQ(catalog.find("window-renamed")->scope, HookScope::window);
    ASSERT_NE(catalog.find("pane-mode-changed"), nullptr);
    EXPECT_EQ(catalog.find("pane-mode-changed")->scope, HookScope::pane);
    EXPECT_EQ(catalog.find("session"), nullptr);
    EXPECT_EQ(catalog.find("SESSION-RENAMED"), nullptr);
    EXPECT_EQ(catalog.find("unsupported-hook"), nullptr);
}
} // namespace
} // namespace tmux_cxx
