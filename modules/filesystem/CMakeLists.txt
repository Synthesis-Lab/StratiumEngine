add_library(StratiumEngine.FileSystem STATIC
    src/FileSystem.cpp
)
add_library(Stratium::FileSystem ALIAS StratiumEngine.FileSystem)

target_include_directories(StratiumEngine.FileSystem PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(StratiumEngine.FileSystem PUBLIC cxx_std_20)

if(BUILD_TESTING)
    add_executable(StratiumEngine.FileSystem.Tests
        tests/FileSystemTests.cpp
    )
    target_link_libraries(
        StratiumEngine.FileSystem.Tests PRIVATE Stratium::FileSystem)
    stratium_copy_mingw_runtime(StratiumEngine.FileSystem.Tests)
    add_test(
        NAME StratiumEngine.FileSystem.Tests
        COMMAND StratiumEngine.FileSystem.Tests
    )
endif()
