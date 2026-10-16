#pragma once

#include "commands/prepared_command.hpp"

namespace tmux_cxx::commands {
/** @brief Retain one validated typed command for independent, repeatable preparation. */
class CommandDefinition {
  public:
    using Preparation = std::move_only_function<PreparedCommand::Execution() const>;
    ///< Copy the immutable typed request into a fresh execution without parsing again.
    /** @brief Own inspectable arguments and immutable typed preparation with separate input and
     * storage charges. */
    CommandDefinition(std::string name, std::vector<std::string> arguments,
                      std::size_t argument_bytes, Preparation preparation,
                      ClientContinuation continuation, CommandOutput output,
                      std::optional<HookDescription> after_hook = std::nullopt,
                      std::shared_ptr<const CommandArguments> parsed_arguments = {})
        : name_(std::move(name)),
          arguments_(std::make_shared<const std::vector<std::string>>(std::move(arguments))),
          argument_bytes_(argument_bytes), retained_bytes_(argument_bytes + name_.size() + 1),
          preparation_(std::move(preparation)), continuation_(continuation), output_(output),
          after_hook_(after_hook), parsed_arguments_(std::move(parsed_arguments)) {
        for (const auto &argument : *arguments_)
            retained_bytes_ += argument.size() + 1;
        if (parsed_arguments_)
            retained_bytes_ += parsed_arguments_->text_bytes();
    }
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
    /** @brief Borrow decoded arguments, excluding the command spelling, until this definition is
     * moved, assigned, or destroyed. */
    std::span<const std::string> arguments() const noexcept {
        return arguments_ ? std::span<const std::string>{*arguments_}
                          : std::span<const std::string>{};
    }
    /** @brief Report decoded input bytes, including the submitted command spelling and terminators.
     */
    std::size_t argument_bytes() const noexcept { return argument_bytes_; }
    /** @brief Charge request input and inspectable canonical arguments, including terminators, to
     * storage admission. */
    std::size_t retained_bytes() const noexcept { return retained_bytes_; }
    /** @brief Return the declared successful client attachment behavior. */
    ClientContinuation continuation() const noexcept { return continuation_; }
    /** @brief Return the declared successful command-stream output behavior. */
    CommandOutput output() const noexcept { return output_; }
    /** @brief Copy the validated typed request into one independently owned execution. */
    PreparedCommand prepare() const {
        return PreparedCommand{name_,   arguments_,  preparation_(),   continuation_,
                               output_, after_hook_, parsed_arguments_};
    }

  private:
    std::string name_; ///< Canonical spelling independent of parser and catalog lifetimes.
    std::shared_ptr<const std::vector<std::string>> arguments_;
    ///< Exact decoded arguments shared with prepared executions without borrowing parser storage.
    std::size_t argument_bytes_;      ///< Original input charge used by command parsing limits.
    std::size_t retained_bytes_;      ///< Request input plus inspectable canonical argument text.
    Preparation preparation_;         ///< Const factory owning the validated concrete request.
    ClientContinuation continuation_; ///< Declared successful attachment behavior.
    CommandOutput output_;            ///< Declared successful output behavior.
    std::optional<HookDescription>
        after_hook_; ///< Copied declaration with static hook-name storage.
    std::shared_ptr<const CommandArguments> parsed_arguments_;
    ///< Immutable parsed facts shared with prepared executions and command hooks.
};
} // namespace tmux_cxx::commands
