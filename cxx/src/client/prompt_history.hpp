#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Own accepted command lines shared by clients; callers serialize access. */
class PromptHistory {
  public:
    /** @brief Retain nonempty UTF-8 commands, skipping consecutive duplicates and evicting oldest
     * entries.
     * @details Commands allow 64 KiB; history retains at most 100 lines and 1 MiB of text.
     */
    Result<bool> record(std::string_view command);
    /** @brief Copy a newest-first history entry; eviction cannot invalidate an earlier copy. */
    std::optional<std::string> recall(std::size_t newest_offset) const;
    /** @brief Report the retained recall range after count and byte eviction. */
    std::size_t size() const noexcept;

  private:
    std::deque<std::string> commands_; ///< Owned accepted lines in oldest-first order.
    std::size_t bytes_ = 0;            ///< Text bytes retained across all entries.
};
} // namespace tmux_cxx
