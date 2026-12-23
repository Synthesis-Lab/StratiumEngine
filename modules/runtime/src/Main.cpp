#include "StratiumEngine/Runtime/RuntimeHost.hpp"

#include <charconv>
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <string_view>

#ifndef STRATIUM_RUNTIME_DEFAULT_PROJECT_ROOT
#define STRATIUM_RUNTIME_DEFAULT_PROJECT_ROOT "."
#endif

int main(int argc, char** argv)
{
    if (argc > 4) {
        std::cerr << "Usage: StratiumEngine.Runtime [project-root] "
                     "[--script=path] [--frames=count]\n";
        return EXIT_FAILURE;
    }

    Stratium::Runtime::Host host;
    Stratium::Runtime::HostConfig config;
    config.project_root = STRATIUM_RUNTIME_DEFAULT_PROJECT_ROOT;
    bool has_project_root = false;
    bool has_frame_limit = false;
    bool has_main_script = false;
    for (int argument_index = 1; argument_index < argc; ++argument_index) {
        const std::string_view argument{argv[argument_index]};
        constexpr std::string_view frame_prefix = "--frames=";
        constexpr std::string_view script_prefix = "--script=";
        if (argument.starts_with(frame_prefix)) {
            if (has_frame_limit) {
                std::cerr << "Only one --frames option may be provided.\n";
                return EXIT_FAILURE;
            }
            const auto value = argument.substr(frame_prefix.size());
            const auto result = std::from_chars(
                value.data(), value.data() + value.size(), config.frame_limit);
            if (value.empty() || result.ec != std::errc{} ||
                result.ptr != value.data() + value.size() ||
                config.frame_limit == 0) {
                std::cerr << "--frames must be a positive integer.\n";
                return EXIT_FAILURE;
            }
            has_frame_limit = true;
        } else if (argument.starts_with(script_prefix)) {
            if (has_main_script || argument.size() == script_prefix.size()) {
                std::cerr << "--script must be provided once with a path.\n";
                return EXIT_FAILURE;
            }
            config.main_script = argument.substr(script_prefix.size());
            has_main_script = true;
        } else if (!has_project_root) {
            config.project_root = argv[argument_index];
            has_project_root = true;
        } else {
            std::cerr << "Usage: StratiumEngine.Runtime [project-root] "
                         "[--script=path] [--frames=count]\n";
            return EXIT_FAILURE;
        }
    }
    if (!host.Initialize(config)) {
        std::cerr << "Runtime startup failed: " << host.GetLastError() << '\n';
        return EXIT_FAILURE;
    }

    const bool run_succeeded = host.Run();
    const std::string run_error = host.GetLastError();
    const bool shutdown_succeeded = host.Shutdown();
    if (!run_succeeded) {
        std::cerr << "Runtime failed: " << run_error << '\n';
    }
    if (!shutdown_succeeded) {
        std::cerr << "Runtime shutdown failed: " << host.GetLastError() << '\n';
    }
    return run_succeeded && shutdown_succeeded
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}