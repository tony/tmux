#pragma once

#include "protocol/tmux/imsg_codec.hpp"

#include <string>
#include <vector>

namespace tmux_cxx::protocol::tmux {
/** @brief Name a local descriptor attached to one client identification frame. */
enum class StockClientDescriptor { none, standard_input, standard_output };

/** @brief Own one encoded client frame and its optional descriptor source. */
struct StockClientFrame {
    Bytes bytes; ///< Complete encoded frame sent without later mutation.
    StockClientDescriptor descriptor = StockClientDescriptor::none; ///< Descriptor sent with it.
};

/** @brief Supply values consumed by a profile's declared client identification sequence. */
struct StockClientIdentification {
    std::uint64_t client_flags = 0;      ///< Client-owned flags in the profile's declared width.
    std::string terminal_type;           ///< NUL-terminated TERM value.
    std::uint32_t terminal_features = 0; ///< Release-sensitive terminal feature mask.
    std::string tty_name;                ///< Terminal path, empty for a command-only client.
    std::string working_directory = "/"; ///< Invoking process working directory.
    std::vector<std::string> terminal_capabilities; ///< Raw terminfo name=value entries.
    std::uint32_t process_id = 0;                   ///< Host process identity sent to the server.
    std::vector<std::string> environment;           ///< Explicit environment entries to forward.
};

/** @brief Encode and validate one client frame without performing descriptor or socket IO. */
StockClientFrame
encode_stock_client_frame(const TmuxProtocolProfile &profile, TmuxMessage message,
                          const Bytes &payload = {},
                          StockClientDescriptor descriptor = StockClientDescriptor::none);

/** @brief Prepare a complete bounded identification sequence without publishing partial traffic. */
Result<std::vector<StockClientFrame>>
encode_stock_client_identification(const TmuxProtocolProfile &profile,
                                   const StockClientIdentification &identification);
} // namespace tmux_cxx::protocol::tmux
