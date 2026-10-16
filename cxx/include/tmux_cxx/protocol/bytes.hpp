#pragma once

#include <cstdint>
#include <vector>

/** @brief Wire contracts and adapters independent of server entity behavior. */
namespace tmux_cxx::protocol {
/** @brief Own uninterpreted wire bytes without assigning them to a protocol or text encoding.
 * @ingroup protocols */
using Bytes = std::vector<std::uint8_t>;
} // namespace tmux_cxx::protocol
