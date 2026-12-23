#pragma once

#include "StratiumEngine/DSL/TypedProgram.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Stratium::DSL {

    struct AnalysisResult
    {
        std::optional<TypedProgram> program;
        std::vector<Diagnostic> diagnostics;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return program.has_value() && diagnostics.empty();
        }
    };

    struct SourceMapEntry
    {
        std::size_t generated_line = 1;
        SourceLocation source;
    };

    struct GeneratedProgram
    {
        std::string lua_source;
        std::vector<SourceMapEntry> source_map;

        [[nodiscard]] std::string SerializeSourceMap() const;
        [[nodiscard]] std::optional<SourceLocation> MapGeneratedLine(
            std::size_t line) const;
    };

    struct CompilationResult
    {
        std::optional<GeneratedProgram> generated;
        std::vector<Diagnostic> diagnostics;

        [[nodiscard]] bool Succeeded() const noexcept
        {
            return generated.has_value() && diagnostics.empty();
        }
    };

    [[nodiscard]] AnalysisResult AnalyzeSource(
        std::string_view source,
        std::string_view source_name = "<memory>");

    [[nodiscard]] CompilationResult CompileSource(
        std::string_view source,
        std::string_view source_name = "<memory>");

    [[nodiscard]] bool ParseSourceMap(
        std::string_view serialized, std::vector<SourceMapEntry>& entries,
        std::string& error);

} // namespace Stratium::DSL
