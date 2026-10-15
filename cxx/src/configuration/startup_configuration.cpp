#include "configuration/startup_configuration.hpp"

#include "commands/command_text.hpp"
#include "text/utf8.hpp"

#include <array>

namespace tmux_cxx::configuration {
namespace {
constexpr std::size_t startup_cause_count_limit =
    256; ///< Maximum retained startup failure records.
constexpr std::size_t startup_cause_byte_limit =
    128U * 1024U; ///< Maximum retained text and terminators.

/** @brief Append valid Unicode or escaped unsafe bytes without exceeding one startup cause's
 * remaining budget. */
bool append_cause_text(std::string &cause, std::string_view bytes, std::size_t limit) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    while (!bytes.empty()) {
        const auto first = static_cast<unsigned char>(bytes.front());
        std::size_t sequence = 1;
        if (first >= 0xc2 && first <= 0xdf)
            sequence = 2;
        else if (first >= 0xe0 && first <= 0xef)
            sequence = 3;
        else if (first >= 0xf0 && first <= 0xf4)
            sequence = 4;
        else if (first >= 0x80)
            sequence = 0;
        const bool preserve = first >= 0x20 && first != 0x7f && sequence != 0 &&
                              sequence <= bytes.size() &&
                              text::valid_utf8(bytes.substr(0, sequence));
        const auto appended = preserve ? sequence : 4;
        if (appended > limit - cause.size())
            return false;
        if (preserve) {
            cause.append(bytes.substr(0, sequence));
            bytes.remove_prefix(sequence);
        } else {
            const std::array escaped{'\\', 'x', digits[first >> 4], digits[first & 0x0f]};
            cause.append(escaped.data(), escaped.size());
            bytes.remove_prefix(1);
        }
    }
    return true;
}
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
    if ((origin &&
         (!append_cause_text(cause, *origin, limit) || !append_cause_text(cause, ":", limit) ||
          !append_cause_text(cause, line, limit) || !append_cause_text(cause, ": ", limit))) ||
        !append_cause_text(cause, message, limit)) {
        causes_truncated_ = true;
        return;
    }
    const auto bytes = cause.size() + 1;
    causes_.push_back(std::move(cause));
    cause_bytes_ += bytes;
}
} // namespace tmux_cxx::configuration
