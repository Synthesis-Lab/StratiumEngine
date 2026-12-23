add_library(StratiumEngine.DSLCompiler STATIC
    src/Compiler.cpp
    src/Lexer.cpp
    src/LuaSourceGenerator.cpp
    src/LuaSourceGenerator.hpp
    src/Parser.cpp
    src/TypeChecker.cpp
    include/StratiumEngine/DSL/Compiler.hpp
    include/StratiumEngine/DSL/TypedProgram.hpp
)
add_library(Stratium::DSLCompiler ALIAS StratiumEngine.DSLCompiler)
target_include_directories(StratiumEngine.DSLCompiler
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_features(StratiumEngine.DSLCompiler PUBLIC cxx_std_20)

add_executable(StratiumEngine.DSLCompiler.CLI src/Main.cpp)
set_target_properties(StratiumEngine.DSLCompiler.CLI PROPERTIES
    OUTPUT_NAME stratium-dsl
)
target_link_libraries(StratiumEngine.DSLCompiler.CLI
    PRIVATE Stratium::DSLCompiler)
stratium_copy_mingw_runtime(StratiumEngine.DSLCompiler.CLI)

if(BUILD_TESTING)
    add_executable(StratiumEngine.DSLCompiler.Tests tests/CompilerTests.cpp)
    target_link_libraries(StratiumEngine.DSLCompiler.Tests
        PRIVATE Stratium::DSLCompiler)
    stratium_copy_mingw_runtime(StratiumEngine.DSLCompiler.Tests)
    add_test(NAME StratiumEngine.DSLCompiler.Tests
        COMMAND StratiumEngine.DSLCompiler.Tests)
    add_test(NAME StratiumEngine.DSLCompiler.CLI.Valid
        COMMAND StratiumEngine.DSLCompiler.CLI check
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/valid.dsl")
    add_test(NAME StratiumEngine.DSLCompiler.CLI.Invalid
        COMMAND StratiumEngine.DSLCompiler.CLI check
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/invalid.dsl")
    set_tests_properties(StratiumEngine.DSLCompiler.CLI.Invalid PROPERTIES
        WILL_FAIL TRUE)
    add_test(NAME StratiumEngine.DSLCompiler.CLI.Compile
        COMMAND StratiumEngine.DSLCompiler.CLI compile
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/valid.dsl"
            "${CMAKE_CURRENT_BINARY_DIR}/valid.generated.lua")
endif()
