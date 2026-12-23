#include "StratiumEngine/DSL/Compiler.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

    int PrintUsage()
    {
        std::cerr << "Usage: stratium-dsl check <source.dsl>\n"
                     "       stratium-dsl compile <source.dsl> [output.lua]\n";
        return 2;
    }

    bool WriteFile(const std::filesystem::path& path, std::string_view content)
    {
        std::ofstream output(path, std::ios::binary);
        if (!output) {
            std::cerr << path.string() << ": error: unable to open output file\n";
            return false;
        }
        output.write(content.data(),
            static_cast<std::streamsize>(content.size()));
        if (!output) {
            std::cerr << path.string() << ": error: unable to write output file\n";
            return false;
        }
        return true;
    }

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4) {
        return PrintUsage();
    }

    const std::string_view command{argv[1]};
    if (command != "check" && command != "compile") {
        return PrintUsage();
    }
    if ((command == "check" && argc != 3) ||
        (command == "compile" && argc > 4)) {
        return PrintUsage();
    }

    const std::filesystem::path source_path{argv[2]};
    const std::string source_name = source_path.string();
    std::ifstream input(source_name, std::ios::binary);
    if (!input) {
        std::cerr << source_name << ": error: unable to open source file\n";
        return 1;
    }
    const std::string source(
        std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});

    const auto report_diagnostics = [](const auto& diagnostics) {
        for (const auto& diagnostic : diagnostics) {
            std::cerr << diagnostic.location.source << ':'
                      << diagnostic.location.line << ':'
                      << diagnostic.location.column << ": error["
                      << diagnostic.code << "]: " << diagnostic.message << '\n';
        }
    };

    if (command == "check") {
        const auto result = Stratium::DSL::AnalyzeSource(source, source_name);
        report_diagnostics(result.diagnostics);
        if (!result.Succeeded()) {
            return EXIT_FAILURE;
        }
        std::cout << source_name << ": no errors\n";
        return EXIT_SUCCESS;
    }

    const auto result = Stratium::DSL::CompileSource(source, source_name);
    report_diagnostics(result.diagnostics);
    if (!result.Succeeded()) {
        return EXIT_FAILURE;
    }

    std::filesystem::path lua_path = argc == 4
        ? std::filesystem::path{argv[3]}
        : source_path;
    if (argc == 3) {
        lua_path.replace_extension(".lua");
    }
    std::filesystem::path map_path = lua_path;
    map_path.replace_extension(".dslmap");
    if (!WriteFile(lua_path, result.generated->lua_source) ||
        !WriteFile(map_path, result.generated->SerializeSourceMap())) {
        return EXIT_FAILURE;
    }
    std::cout << "Wrote " << lua_path.string() << " and "
              << map_path.string() << '\n';
    return EXIT_SUCCESS;
}
