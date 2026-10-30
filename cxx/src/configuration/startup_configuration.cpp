#include "configuration/startup_configuration.hpp"

#include "commands/command_text.hpp"
#include "text/diagnostic_text.hpp"

namespace tmux_cxx::configuration {
namespace {
constexpr std::size_t startup_cause_count_limit =
    256; ///< Maximum retained startup failure records.
constexpr std::size_t startup_cause_byte_limit =
    128U * 1024U; ///< Maximum retained text and terminators.

} // namespace

Result<void> StartupConfiguration::configure(std::optional<std::string> path) {
    if (started())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "startup configuration already began"});
    if (path &&
        (path->empty() || path->front() != '/' ||
         path->size() > commands::command_file_name_byte_limit || path->find('\0') != path->npos))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "startup configuration requires an absolute path"});
    if (path && path->find_first_of("*?[") != std::string::npos)
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "startup configuration glob characters are unsupported"});
    file_ = std::move(path);
    phase_ = file_ ? Phase::selected : Phase::disabled;
    return {};
}

Result<void> StartupConfiguration::begin(commands::CommandQueue &queue,
                                         const commands::CommandCatalog &catalog,
                                         std::optional<ClientId> initial) {
    if (phase_ != Phase::selected)
        return {};
    auto filename = *file_;
    if (filename.ends_with(';'))
        filename.insert(filename.size() - 1, 1, '\\');
    const std::array<std::string, 3> arguments{"source-file", "--", std::move(filename)};
    const auto source = commands::CommandList::from_arguments(catalog, arguments);
    if (!source)
        return std::unexpected(source.error());
    if (auto admitted = queue.enqueue(*source, {}, commands::CommandSource::startup); !admitted)
        return admitted;
    initial_ = initial;
    phase_ = Phase::running;
    return {};
}

void StartupConfiguration::observe(const commands::CommandQueueEvent &event) {
    if (phase_ != Phase::running || event.source != commands::CommandSource::startup)
        return;
    if (!event.outcome)
        retain_failure(event);
    if (event.list_finished)
        phase_ = Phase::finished;
}

void StartupConfiguration::disconnect(ClientId client) noexcept {
    if (initial_ == client)
        initial_.reset();
}

void StartupConfiguration::retain_failure(const commands::CommandQueueEvent &event) {
    const auto &message = event.outcome.error().message;
    const bool runtime = event.kind == commands::CommandQueueEventKind::fired ||
                         event.kind == commands::CommandQueueEventKind::resumed;
    const auto origin = runtime ? event.location.file : nullptr;
    const auto line = origin ? std::to_string(event.location.line) : std::string{};
    const auto available = startup_cause_byte_limit - cause_bytes_;
    if (causes_.size() >= startup_cause_count_limit || available == 0) {
        causes_truncated_ = true;
        return;
    }
    std::string cause;
    const auto limit = available - 1;
    if ((origin && (!text::append_diagnostic_text(cause, *origin, limit) ||
                    !text::append_diagnostic_text(cause, ":", limit) ||
                    !text::append_diagnostic_text(cause, line, limit) ||
                    !text::append_diagnostic_text(cause, ": ", limit))) ||
        !text::append_diagnostic_text(cause, message, limit)) {
        causes_truncated_ = true;
        return;
    }
    const auto bytes = cause.size() + 1;
    causes_.push_back(std::move(cause));
    cause_bytes_ += bytes;
}
} // namespace tmux_cxx::configuration
