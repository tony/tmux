#include "cli/action_catalog.hpp"
#include "cli/client_options.hpp"
#include "configuration/source_file_reader.hpp"

#include <tmux_cxx/server/server.hpp>

#include <charconv>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
/** @brief Parse one owned output descriptor without accepting negatives or a trailing suffix. */
int parse_output_descriptor(std::string_view text) {
    int descriptor = -1;
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), descriptor);
    if (error != std::errc{} || end != text.data() + text.size() || descriptor < 0) {
        throw std::invalid_argument("invalid output descriptor");
    }
    return descriptor;
}
} // namespace
/** @brief Select daemon startup or invoke one registered command-line adapter. */
int main(int argc, char **argv) {
    try {
        if (argc == 5 && std::string_view(argv[1]) == "read-source-file" &&
            std::string_view(argv[2]) == "--descriptor")
            return tmux_cxx::configuration::run_source_file_read_helper(
                parse_output_descriptor(argv[3]), argv[4]);
        if (argc >= 4 && std::string_view(argv[1]) == "serve" &&
            std::string_view(argv[2]) == "--socket") {
            int readiness_descriptor = -1;
            int initial_stock_descriptor = -1;
            std::optional<std::string> configuration_file;
            for (int index = 4; index < argc; index += 2) {
                if (index + 1 >= argc)
                    throw std::invalid_argument("invalid serve arguments");
                const std::string_view flag{argv[index]};
                if (flag == "--ready-fd" && readiness_descriptor < 0)
                    readiness_descriptor = parse_output_descriptor(argv[index + 1]);
                else if (flag == "--initial-client-fd" && initial_stock_descriptor < 0)
                    initial_stock_descriptor = parse_output_descriptor(argv[index + 1]);
                else if (flag == "--config" && !configuration_file)
                    configuration_file = argv[index + 1];
                else
                    throw std::invalid_argument("invalid serve arguments");
            }
            return tmux_cxx::run_server(argv[3], readiness_descriptor,
                                        std::move(configuration_file), initial_stock_descriptor);
        }
        auto action_catalog = tmux_cxx::cli::build_action_catalog();
        if (!action_catalog) {
            throw std::runtime_error(action_catalog.error().message);
        }
        if (argc == 2 && std::string_view(argv[1]) == "--help") {
            std::cout << "usage: tmux-cxx [--socket PATH] [--profile NAME] [-N] [COMMAND]\n"
                         "       tmux-cxx serve --socket PATH [--config ABS_PATH]\n"
                         "Bare invocation creates an attached session.\n";
            if (auto usage = action_catalog->write_usage(std::cout, "       tmux-cxx "); !usage)
                throw std::runtime_error(usage.error().message);
            return 0;
        }
        std::vector<std::string_view> client_arguments;
        client_arguments.reserve(static_cast<std::size_t>(argc - 1));
        for (int index = 1; index < argc; ++index)
            client_arguments.emplace_back(argv[index]);
        auto options = tmux_cxx::cli::read_client_options(client_arguments);
        if (!options)
            throw std::invalid_argument(options.error().message);
        tmux_cxx::cli::ActionInvocation invocation{
            std::move(options->endpoint), std::cout, options->profile, 0, 1, 2,
            options->start_policy};
        auto action_result = action_catalog->invoke(invocation, options->arguments);
        if (!action_result)
            throw std::runtime_error(action_result.error().message);
        return *action_result;
    } catch (const std::exception &error) {
        std::cerr << "tmux-cxx: " << error.what() << '\n';
        return 1;
    }
}
