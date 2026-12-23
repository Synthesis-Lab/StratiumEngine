#include "StratiumEngine/DSL/Compiler.hpp"

#include "Parser.hpp"
#include "LuaSourceGenerator.hpp"
#include "Token.hpp"
#include "TypeChecker.hpp"

#include <utility>

namespace Stratium::DSL {

    const char* TypeName(Type type) noexcept
    {
        switch (type) {
        case Type::Invalid: return "<invalid>";
        case Type::Void: return "void";
        case Type::Bool: return "bool";
        case Type::I32: return "i32";
        case Type::U32: return "u32";
        case Type::F32: return "f32";
        case Type::F64: return "f64";
        case Type::String: return "string";
        case Type::Entity: return "Entity";
        case Type::Vec2: return "Vec2";
        case Type::Vec3: return "Vec3";
        case Type::Vec4: return "Vec4";
        case Type::Quat: return "Quat";
        }
        return "<invalid>";
    }

    AnalysisResult AnalyzeSource(
        std::string_view source,
        std::string_view source_name)
    {
        auto lexed = Detail::Lex(source, source_name);
        if (!lexed.diagnostics.empty()) {
            return {std::nullopt, std::move(lexed.diagnostics)};
        }

        auto parsed = Detail::Parse(std::move(lexed.tokens));
        if (!parsed.program || !parsed.diagnostics.empty()) {
            return {std::nullopt, std::move(parsed.diagnostics)};
        }

        auto checked = Detail::CheckTypes(std::move(*parsed.program));
        if (!checked.diagnostics.empty()) {
            return {std::nullopt, std::move(checked.diagnostics)};
        }
        return {std::move(checked.program), {}};
    }

    CompilationResult CompileSource(
        std::string_view source,
        std::string_view source_name)
    {
        auto analysis = AnalyzeSource(source, source_name);
        if (!analysis.Succeeded()) {
            return {std::nullopt, std::move(analysis.diagnostics)};
        }
        return {
            Detail::GenerateLuaSource(*analysis.program), {}};
    }

} // namespace Stratium::DSL
