#include "StratiumEngine/DSL/Compiler.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    const Stratium::DSL::Diagnostic* FindDiagnostic(
        const Stratium::DSL::AnalysisResult& result,
        std::string_view code)
    {
        for (const auto& diagnostic : result.diagnostics) {
            if (diagnostic.code == code) {
                return &diagnostic;
            }
        }
        return nullptr;
    }

    void TestValidProgramAndTypedLocals()
    {
        constexpr std::string_view source = R"dsl(
import stratium.math;
import stratium.input;
import stratium.runtime;

component Motion {
    speed: f32;
    entity: Entity;
    label: string;
}

fn step(amount: u32) -> u32 {
    if amount >= 1 {
        return amount;
    } else {
        return amount + 1;
    }
}

fn update(dt: f32) -> void {
    var position: Vec3 = math.vec3(0.0, 1.0, 2.0);
    let speed = 3.0;
    var offset = position.x + speed * dt;
    position.y = offset;
    if input.was_key_pressed("SPACE") {
        runtime.quit();
    }
}
)dsl";

        const auto result = Stratium::DSL::AnalyzeSource(source, "valid.dbs");
        Check(result.Succeeded(),
            "valid declarations, expressions, and approved calls should type-check");
        Check(result.program->imports.size() == 3 &&
                  result.program->components.size() == 1 &&
                  result.program->functions.size() == 2,
            "typed program should retain import, component, and function declarations");
        const auto& update = result.program->functions[1];
        Check(update.body.size() == 5,
            "typed function should retain its statements in source order");
        Check(update.body[1].declared_type == Stratium::DSL::Type::F32,
            "uncontextualized floating-point literal should default to f32");
        Check(update.body[2].declared_type == Stratium::DSL::Type::F32,
            "local initializer inference should record its resolved type");
        Check(update.body[2].expression.type == Stratium::DSL::Type::F32,
            "typed IR should annotate expression result types");
    }

    void TestRequiredStaticInterfacesAndUnknownTypes()
    {
        const auto missing_parameter_type = Stratium::DSL::AnalyzeSource(
            "fn bad(value) -> i32 { return 1; }", "missing-type.dsl");
        Check(!missing_parameter_type.Succeeded() &&
                  FindDiagnostic(missing_parameter_type, "DSL200") != nullptr,
            "function parameters without explicit types should be rejected");

        const auto dynamic_any = Stratium::DSL::AnalyzeSource(
            "component Data { value: any; }", "any-type.dsl");
        Check(!dynamic_any.Succeeded() &&
                  FindDiagnostic(dynamic_any, "DSL200") != nullptr &&
                  dynamic_any.diagnostics.front().message.find("Unknown type 'any'") !=
                      std::string::npos,
            "the dynamic any type should be rejected as unknown");
    }

    void TestInvalidConversionsAndReturnPaths()
    {
        const auto mismatch = Stratium::DSL::AnalyzeSource(
            "fn bad(value: f32) -> i32 { return value; }", "mismatch.dsl");
        Check(!mismatch.Succeeded() &&
                  FindDiagnostic(mismatch, "DSL321") != nullptr,
            "implicit numeric conversions should be rejected");

        const auto missing_return = Stratium::DSL::AnalyzeSource(
            "fn bad(flag: bool) -> i32 { if flag { return 1; } }",
            "missing-return.dsl");
        Check(!missing_return.Succeeded() &&
                  FindDiagnostic(missing_return, "DSL303") != nullptr,
            "non-void functions must return on every control-flow path");

        const auto invalid_cast = Stratium::DSL::AnalyzeSource(
            "fn bad(value: string) -> i32 { return value as i32; }",
            "invalid-cast.dsl");
        Check(!invalid_cast.Succeeded() &&
                  FindDiagnostic(invalid_cast, "DSL320") != nullptr,
            "casts outside the numeric type family should be rejected");
    }

    void TestUnsupportedConstructsAndIntegerBoundaries()
    {
        const auto dynamic_table = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { let value = {}; }", "table.dsl");
        Check(!dynamic_table.Succeeded() &&
                  FindDiagnostic(dynamic_table, "DSL200") != nullptr,
            "Lua table syntax should not enter the first DSL grammar");

        const auto overflow = Stratium::DSL::AnalyzeSource(
            "fn bad() -> i32 { return 2147483648; }", "overflow.dsl");
        Check(!overflow.Succeeded() &&
                  FindDiagnostic(overflow, "DSL313") != nullptr,
            "an out-of-range default i32 literal should be rejected");

        const auto checked_cast = Stratium::DSL::AnalyzeSource(
            "fn convert(value: f64) -> i32 { return value as i32; }",
            "cast.dsl");
        Check(checked_cast.Succeeded(),
            "an explicit numeric cast should type-check for runtime checking");
    }

    void TestLexerAndGrammarBoundaries()
    {
        const auto malformed_number = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { let value = 1e+; }", "number.dsl");
        Check(FindDiagnostic(malformed_number, "DSL100") != nullptr,
            "malformed exponent syntax should be rejected by the lexer");

        const auto unterminated_string = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { let value = \"unfinished; }", "string.dsl");
        Check(FindDiagnostic(unterminated_string, "DSL103") != nullptr,
            "unterminated string literals should have a lexer diagnostic");

        const auto unsupported_loop = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { for value in values { } }", "for-loop.dsl");
        Check(FindDiagnostic(unsupported_loop, "DSL200") != nullptr,
            "constructs outside the v1 grammar should fail during parsing");

        const auto valid_loop = Stratium::DSL::AnalyzeSource(
            "fn count_to(limit: i32) -> i32 { "
            "var count: i32 = 0; "
            "while count < limit { count = count + 1; } "
            "return count; }",
            "while-loop.dsl");
        Check(valid_loop.Succeeded(),
            "the supported while grammar and mutable locals should type-check");
    }

    void TestComponentAndCapabilityTypeErrors()
    {
        const auto duplicate_field = Stratium::DSL::AnalyzeSource(
            "component Motion { speed: f32; speed: u32; }",
            "duplicate-field.dsl");
        Check(FindDiagnostic(duplicate_field, "DSL300") != nullptr,
            "component field names must be unique");

        const auto void_parameter = Stratium::DSL::AnalyzeSource(
            "fn bad(value: void) -> void {}", "void-parameter.dsl");
        Check(FindDiagnostic(void_parameter, "DSL301") != nullptr,
            "void is not a valid function parameter type");

        const auto immutable_assignment = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { let count: i32 = 1; count = 2; }",
            "immutable.dsl");
        Check(FindDiagnostic(immutable_assignment, "DSL310") != nullptr,
            "immutable locals must reject assignment");

        const auto invalid_overload = Stratium::DSL::AnalyzeSource(
            "import stratium.math;\n"
            "fn bad() -> void { math.length(\"not-a-vector\"); }",
            "overload.dbs");
        Check(FindDiagnostic(invalid_overload, "DSL322") != nullptr,
            "capability overloads must reject arguments with unsupported types");
    }

    void TestStableSourceMappedDiagnostics()
    {
        constexpr std::string_view source =
            "fn main() -> void {\n"
            "  var count: i32 = true;\n"
            "}\n";
        const auto result =
            Stratium::DSL::AnalyzeSource(source, "location.dsl");
        const auto* diagnostic = FindDiagnostic(result, "DSL321");
        Check(diagnostic != nullptr,
            "type errors should produce a deterministic diagnostic");
        Check(diagnostic->location.source == "location.dsl" &&
                  diagnostic->location.line == 2 &&
                  diagnostic->location.column == 20,
            "diagnostics should preserve one-based source line and column");
        Check(diagnostic->message == "Expected type 'i32', received 'bool'.",
            "diagnostic wording should remain stable for the same source error");
    }

    void TestLuaGenerationAndSourceMap()
    {
        constexpr std::string_view source =
            "import stratium.runtime;\n"
            "fn main() -> void {\n"
            "    runtime.quit();\n"
            "}\n";
        const auto first = Stratium::DSL::CompileSource(source, "sample.dbs");
        const auto second = Stratium::DSL::CompileSource(source, "sample.dbs");
        Check(first.Succeeded() && second.Succeeded(),
            "valid typed DSL should generate Lua source");
        Check(first.generated->lua_source ==
                  "local __stratium_dsl_api = __stratium_dsl_api\n"
                  "-- import stratium.runtime\n"
                  "function main()\n"
                  "    __stratium_dsl_api.runtime.quit()\n"
                  "end\n",
            "generated output should be readable Lua 5.1 with allowlisted calls");
        Check(first.generated->lua_source == second.generated->lua_source &&
                  first.generated->SerializeSourceMap() ==
                      second.generated->SerializeSourceMap(),
            "code generation and source map should be deterministic");
        const auto mapped = first.generated->MapGeneratedLine(4);
        Check(mapped && mapped->source == "sample.dbs" &&
                  mapped->line == 3 && mapped->column == 5,
            "generated Lua lines should resolve to Dubsar source locations");
        Check(first.generated->SerializeSourceMap().starts_with(
                  "stratium-dsl-map-v1\n"),
            "source maps should carry an explicit version header");
    }

    void TestDubsarImportsAndFloatDefaults()
    {
        const auto qualified = Stratium::DSL::CompileSource(
            "import stratium;\n"
            "fn main() -> void {\n"
            "    let down = stratium.input.is_key_down(\"SPACE\");\n"
            "    if down { stratium.runtime.quit(); }\n"
            "}\n",
            "qualified.dbs");
        Check(qualified.Succeeded(),
            "import stratium should allow qualified engine calls");
        Check(qualified.generated->lua_source.find(
                  "__stratium_dsl_api.input.is_key_down(\"SPACE\")") !=
                  std::string::npos &&
                  qualified.generated->lua_source.find(
                      "__stratium_dsl_api.runtime.quit()") !=
                      std::string::npos,
            "qualified calls should lower to the canonical capability table");

        const auto unqualified_with_root = Stratium::DSL::AnalyzeSource(
            "import stratium;\n"
            "fn main() -> void { runtime.quit(); }\n",
            "unqualified.dbs");
        Check(!unqualified_with_root.Succeeded() &&
                  FindDiagnostic(unqualified_with_root, "DSL324") != nullptr,
            "import stratium must require qualified stratium.<module> access");

        const auto qualified_with_submodule = Stratium::DSL::AnalyzeSource(
            "import stratium.runtime;\n"
            "fn main() -> void { stratium.runtime.quit(); }\n",
            "qualified-sub.dbs");
        Check(!qualified_with_submodule.Succeeded() &&
                  FindDiagnostic(qualified_with_submodule, "DSL324") != nullptr,
            "import stratium.runtime must not enable stratium.* access");

        const auto missing_import = Stratium::DSL::AnalyzeSource(
            "fn main() -> void { runtime.quit(); }\n",
            "missing-import.dbs");
        Check(!missing_import.Succeeded() &&
                  FindDiagnostic(missing_import, "DSL324") != nullptr,
            "engine capabilities must fail if their module is not imported");

        const auto unapproved_import = Stratium::DSL::AnalyzeSource(
            "import stratium.ffi;\nfn main() -> void {}\n",
            "unapproved.dbs");
        Check(!unapproved_import.Succeeded() &&
                  FindDiagnostic(unapproved_import, "DSL323") != nullptr,
            "unapproved engine modules such as ffi must be rejected");

        const auto unknown_root_import = Stratium::DSL::AnalyzeSource(
            "import unknown;\nfn main() -> void {}\n",
            "unknown-root.dbs");
        Check(!unknown_root_import.Succeeded() &&
                  FindDiagnostic(unknown_root_import, "DSL323") != nullptr,
            "unknown root modules must be rejected");

        const auto duplicate_import = Stratium::DSL::AnalyzeSource(
            "import stratium.input;\nimport stratium.input;\n"
            "fn main() -> void {}\n",
            "duplicate-import.dbs");
        Check(!duplicate_import.Succeeded() &&
                  FindDiagnostic(duplicate_import, "DSL300") != nullptr,
            "duplicate imports must be rejected");

        const auto late_import = Stratium::DSL::AnalyzeSource(
            "fn main() -> void {}\nimport stratium.input;\n",
            "late-import.dbs");
        Check(!late_import.Succeeded() &&
                  FindDiagnostic(late_import, "DSL200") != nullptr,
            "imports must appear before component and function declarations");

        const auto explicit_f64 = Stratium::DSL::AnalyzeSource(
            "fn value() -> f64 { let x: f64 = 1.5; return x; }\n",
            "explicit-f64.dbs");
        Check(explicit_f64.Succeeded(),
            "explicit f64 context should still accept floating-point literals");

        const auto float_default_mismatch = Stratium::DSL::AnalyzeSource(
            "fn bad() -> i32 { let x = 1.5; return x; }\n",
            "f32-default.dbs");
        Check(!float_default_mismatch.Succeeded() &&
                  FindDiagnostic(float_default_mismatch, "DSL321") != nullptr &&
                  float_default_mismatch.diagnostics.front().message ==
                      "Expected type 'i32', received 'f32'.",
            "uncontextualized float literals should default to f32");

        const auto float_overflow_f32 = Stratium::DSL::AnalyzeSource(
            "fn bad() -> void { let x = 1e40; }\n",
            "f32-overflow.dbs");
        Check(!float_overflow_f32.Succeeded() &&
                  FindDiagnostic(float_overflow_f32, "DSL313") != nullptr,
            "uncontextualized float literals exceeding f32 max should fail");
    }

    void TestGeneratedDslCannotNameInternalOrHostFacilities()
    {
        const auto ffi_access = Stratium::DSL::CompileSource(
            "fn main() -> void { ffi.cdef(\"bad\"); }", "ffi.dsl");
        Check(!ffi_access.Succeeded(),
            "DSL source must not call FFI or unknown host globals");

        const auto internal_access = Stratium::DSL::CompileSource(
            "fn __stratium_dsl_fake() -> void {}", "internal.dsl");
        Check(!internal_access.Succeeded(),
            "DSL source must not shadow generated Runtime helper names");
    }

    void TestSourceMapDeserialization()
    {
        const auto generated = Stratium::DSL::CompileSource(
            "import stratium.runtime;\nfn main() -> void { runtime.quit(); }",
            "source file.dbs");
        Check(generated.Succeeded(), "source map fixture should compile");

        std::vector<Stratium::DSL::SourceMapEntry> entries;
        std::string error;
        Check(Stratium::DSL::ParseSourceMap(
                  generated.generated->SerializeSourceMap(), entries, error),
            "serialized source map should parse");
        Check(!entries.empty() && entries.back().source.source == "source file.dbs" &&
                  entries.back().source.line == 2,
            "source map parsing should retain escaped source names and locations");

        Check(!Stratium::DSL::ParseSourceMap(
                  "stratium-dsl-map-v2\n", entries, error) &&
                  !error.empty(),
            "unknown source map versions should fail with an explicit error");
        Check(!Stratium::DSL::ParseSourceMap(
                  "stratium-dsl-map-v1\n1\tbad%Q0.dsl\t1\t1\n",
                  entries, error),
            "invalid percent escapes should be rejected");
    }

} // namespace

int main()
{
    TestValidProgramAndTypedLocals();
    TestRequiredStaticInterfacesAndUnknownTypes();
    TestInvalidConversionsAndReturnPaths();
    TestUnsupportedConstructsAndIntegerBoundaries();
    TestLexerAndGrammarBoundaries();
    TestComponentAndCapabilityTypeErrors();
    TestStableSourceMappedDiagnostics();
    TestLuaGenerationAndSourceMap();
    TestDubsarImportsAndFloatDefaults();
    TestSourceMapDeserialization();
    TestGeneratedDslCannotNameInternalOrHostFacilities();
    std::cout << "DSL compiler frontend tests passed.\n";
    return EXIT_SUCCESS;
}
