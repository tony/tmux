#include "window/window_name.hpp"

#include <array>
#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Initial names follow one-argument tmux 3.7 display escaping without shell evaluation. */
TEST(WindowName, InitialNameUsesEscapedLiteralArgument) {
    /** @brief Pair one literal command argument with its pinned initial display name. */
    struct Example {
        std::string_view command; ///< One original argv item, never parsed into shell words.
        std::string_view name;    ///< Literal result of the pinned display-name pipeline.
    };
    constexpr std::array examples{
        Example{"/bin/sh", "sh"},
        Example{"exec /usr/bin/vi -R", "vi"},
        Example{" exec /bin/cat", "exec"},
        Example{"--/bin/cat", "cat"},
        Example{"./tool arg", "_/tool"},
        Example{"name:a.b", "name_a_b"},
        Example{"/tmp/tool///", "tool"},
        Example{"", "''"},
        Example{"foo\"bar", "'foo"},
        Example{"\"/bin/echo\"", "'"},
        Example{"$HOME/bin/tool", "\\\\$HOME/bin/tool"},
        Example{"~/tool", "\\\\~/tool"},
        Example{"~", "\\\\~"},
        Example{"\"", "\\\\"},
        Example{"foo\\bar", "foo\\\\\\\\bar"},
        Example{"foo\tbar", "foo\\\\tbar"},
        Example{"\xff", "\\\\377"},
        Example{"écho", "écho"},
        Example{"café", "caf"},
    };
    for (const auto &example : examples) {
        SCOPED_TRACE(example.command);
        const auto name = default_window_name(example.command);
        ASSERT_TRUE(name) << name.error().message;
        EXPECT_EQ(*name, example.name);
    }
    const std::array rejected{std::string{" "},      std::string{"-"},
                              std::string{"é"},      std::string(129, 'a'),
                              std::string(33, '\\'), std::string{"bad\0name", 8}};
    for (const auto &command : rejected) {
        const auto name = default_window_name(command);
        ASSERT_FALSE(name);
        EXPECT_EQ(name.error().code, TmuxErrorCode::invalid_argument);
    }
}
} // namespace tmux_cxx
