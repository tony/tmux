#include "client/terminfo.hpp"

#include <array>
#include <cstring>

#include <curses.h>
#include <term.h>

namespace tmux_cxx {
namespace {
constexpr std::size_t capability_budget = 64 * 1024; ///< Aggregate copied capability byte limit.

/** @brief Restore ncurses selection and release only newly allocated terminal metadata. */
class TerminfoSelection {
  public:
    /** @brief Remember the previous selection and the metadata selected by setupterm. */
    explicit TerminfoSelection(TERMINAL *previous) : previous_(previous), selected_(cur_term) {}
    /** @brief Preserve metadata owned by an earlier caller, including setupterm cache reuse. */
    ~TerminfoSelection() {
        ::set_curterm(previous_);
        if (selected_ != nullptr && selected_ != previous_) {
            ::del_curterm(selected_);
        }
    }
    /** @brief Prevent duplicating the ncurses cleanup obligation. */
    TerminfoSelection(const TerminfoSelection &) = delete;
    /** @brief Prevent replacing another active ncurses cleanup obligation. */
    TerminfoSelection &operator=(const TerminfoSelection &) = delete;

  private:
    TERMINAL *previous_; ///< Borrowed selection restored before destruction.
    TERMINAL *selected_; ///< Setup metadata released unless it belonged to the earlier caller.
};

/** @brief Copy one capability while bounding allocation before reading its complete value. */
Result<void> append_capability(ClientTerminfo &result, std::size_t &used, std::string_view name,
                               const char *value) {
    const auto value_size = ::strnlen(value, capability_budget + 1);
    if (value_size > capability_budget || name.size() + value_size + 2 > capability_budget - used) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "terminal capabilities exceed 64 KiB"});
    }
    used += name.size() + value_size + 2;
    result.capabilities.emplace_back(std::string(name) + "=" + std::string(value, value_size));
    return {};
}

/** @brief Omit terminfo padding directives from emergency restoration on modern terminals. */
std::string without_padding(std::string_view value) {
    std::string result;
    for (std::size_t offset = 0; offset < value.size();) {
        if (value.substr(offset).starts_with("$<")) {
            const auto end = value.find('>', offset + 2);
            if (end != std::string_view::npos) {
                offset = end + 1;
                continue;
            }
        }
        result.push_back(value[offset++]);
    }
    return result;
}
} // namespace

Result<ClientTerminfo> read_client_terminfo(std::string_view terminal_type, int output_descriptor) {
    if (terminal_type.empty() || terminal_type.size() > 256 ||
        terminal_type.find('\0') != std::string_view::npos) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "invalid TERM value"});
    }
    auto *previous = cur_term;
    int setup_status = 0;
    const std::string terminal_name(terminal_type);
    const auto setup_result = ::setupterm(terminal_name.c_str(), output_descriptor, &setup_status);
    TerminfoSelection selection(previous);
    if (setup_result == ERR || setup_status != 1) {
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "terminal description unavailable: " + terminal_name});
    }
    ClientTerminfo result;
    std::size_t used = 0;
    for (std::size_t index = 0; strnames[index] != nullptr; ++index) {
        const auto *value = ::tigetstr(strnames[index]);
        if (value == nullptr || value == reinterpret_cast<char *>(-1)) {
            continue;
        }
        if (auto appended = append_capability(result, used, strnames[index], value); !appended) {
            return std::unexpected(appended.error());
        }
    }
    for (std::size_t index = 0; numnames[index] != nullptr; ++index) {
        const auto value = ::tigetnum(numnames[index]);
        if (value >= 0) {
            const auto text = std::to_string(value);
            if (auto appended = append_capability(result, used, numnames[index], text.c_str());
                !appended) {
                return std::unexpected(appended.error());
            }
        }
    }
    for (std::size_t index = 0; boolnames[index] != nullptr; ++index) {
        const auto value = ::tigetflag(boolnames[index]);
        if (value >= 0) {
            if (auto appended =
                    append_capability(result, used, boolnames[index], value ? "1" : "0");
                !appended) {
                return std::unexpected(appended.error());
            }
        }
    }
    for (const auto *name : std::array{"rmkx", "sgr0", "rmcup", "cnorm"}) {
        const auto *value = ::tigetstr(name);
        if (value != nullptr && value != reinterpret_cast<char *>(-1)) {
            const auto length = ::strnlen(value, capability_budget + 1);
            if (length > capability_budget ||
                length > capability_budget - result.restoration.size()) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "terminal restoration exceeds 64 KiB"});
            }
            result.restoration += without_padding(std::string_view(value, length));
        }
    }
    return result;
}
} // namespace tmux_cxx
