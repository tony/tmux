#pragma once

#include "commands/prepared_command.hpp"

namespace tmux_cxx::commands {
/** @brief Retain one validated typed command for independent, repeatable preparation. */
class CommandDefinition {
  public:
    using Preparation = std::move_only_function<PreparedCommand::Execution() const>;
    ///< Copy the immutable typed request into a fresh execution without parsing again.
    /** @brief Own canonical spelling, argument bounds, delivery metadata, and immutable
     * preparation.
     */
    CommandDefinition(std::string name, std::size_t argument_bytes, Preparation preparation,
                      ClientContinuation continuation, CommandOutput output)
        : name_(std::move(name)), argument_bytes_(argument_bytes),
          preparation_(std::move(preparation)), continuation_(continuation), output_(output) {}
    /** @brief Transfer the immutable request definition into its storage owner. */
    CommandDefinition(CommandDefinition &&) noexcept = default;
    /** @brief Replace a definition through exclusive ownership transfer. */
    CommandDefinition &operator=(CommandDefinition &&) noexcept = default;
    /** @brief Prevent copying the erased definition outside its immutable storage. */
    CommandDefinition(const CommandDefinition &) = delete;
    /** @brief Prevent assigning duplicate erased definition ownership. */
    CommandDefinition &operator=(const CommandDefinition &) = delete;
    /** @brief Return the canonical stock spelling retained independently of the catalog. */
    std::string_view name() const noexcept { return name_; }
    /** @brief Report retained argument bytes including their terminators. */
    std::size_t argument_bytes() const noexcept { return argument_bytes_; }
    /** @brief Return the declared successful client attachment behavior. */
    ClientContinuation continuation() const noexcept { return continuation_; }
    /** @brief Return the declared successful command-stream output behavior. */
    CommandOutput output() const noexcept { return output_; }
    /** @brief Copy the validated typed request into one independently owned execution. */
    PreparedCommand prepare() const {
        return PreparedCommand{name_, argument_bytes_, preparation_(), continuation_, output_};
    }

  private:
    std::string name_; ///< Canonical spelling independent of parser and catalog lifetimes.
    std::size_t argument_bytes_;      ///< Retained argument bytes used by queue admission.
    Preparation preparation_;         ///< Const factory owning the validated concrete request.
    ClientContinuation continuation_; ///< Declared successful attachment behavior.
    CommandOutput output_;            ///< Declared successful output behavior.
};
} // namespace tmux_cxx::commands
