#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <compare>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace tmux_cxx::configuration {
class SourceFileReader;
/** @brief Identify one source-file acquisition independently of its protocol stream. */
struct SourceFileReadId {
    std::uint64_t value = 0; ///< Nonzero reader-local identity, never reused by that reader.
    /** @brief Compare acquisition identities without borrowing their resource owners. */
    auto operator<=>(const SourceFileReadId &) const = default;
};
/** @brief Own one source-file result and cancel unfinished acquisition when discarded. */
class SourceFileRead {
  public:
    /** @brief Start without an acquisition or terminal result. */
    SourceFileRead() = default;
    /** @brief Cancel this lease without blocking for helper or client cleanup. */
    ~SourceFileRead();
    /** @brief Transfer result and cancellation ownership, leaving the source empty. */
    SourceFileRead(SourceFileRead &&other) noexcept;
    /** @brief Cancel the previous lease before adopting the replacement. */
    SourceFileRead &operator=(SourceFileRead &&other) noexcept;
    /** @brief Prevent copying one acquisition's cancellation obligation. */
    SourceFileRead(const SourceFileRead &) = delete;
    /** @brief Prevent assigning duplicate result ownership. */
    SourceFileRead &operator=(const SourceFileRead &) = delete;
    /** @brief Return pending or consume one completed byte string or terminal failure. */
    Result<std::optional<std::string>> take();
    /** @brief Cancel this lease while its reader retains outstanding transport or helper cleanup.
     */
    void cancel() noexcept;

  private:
    friend class SourceFileReader;
    struct State;
    /** @brief Adopt completion state owned jointly with its acquisition resource record. */
    explicit SourceFileRead(std::shared_ptr<State> state) noexcept : state_(std::move(state)) {}
    std::shared_ptr<State> state_; ///< Completion state containing no server or entity borrows.
};
} // namespace tmux_cxx::configuration
