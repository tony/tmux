#pragma once

#include <sys/resource.h>

/** @brief Fixtures that own only their test process's temporary resource constraints. */
namespace tmux_cxx::test {
/** @brief Restore the test process's descriptor limit after forcing a real spawn failure. */
class DescriptorLimitGuard {
  public:
    /** @brief Retain the original descriptor limit before any test mutation. */
    DescriptorLimitGuard() : valid_(::getrlimit(RLIMIT_NOFILE, &original_) == 0) {}
    /** @brief Restore the original limit even when a test exits through an assertion. */
    ~DescriptorLimitGuard() { (void)restore(); }
    /** @brief Prevent new descriptors while leaving existing pane PTYs usable. */
    bool block_allocation() const {
        const rlimit blocked{0, original_.rlim_max};
        return valid_ && ::setrlimit(RLIMIT_NOFILE, &blocked) == 0;
    }
    /** @brief Restore descriptor allocation before later test setup or assertions. */
    bool restore() {
        if (!valid_) {
            return true;
        }
        if (::setrlimit(RLIMIT_NOFILE, &original_) != 0) {
            return false;
        }
        valid_ = false;
        return true;
    }

  private:
    rlimit original_{}; ///< Owned process limit restored at scope exit.
    bool valid_;        ///< Original limit was obtained and still needs restoration.
};
} // namespace tmux_cxx::test
