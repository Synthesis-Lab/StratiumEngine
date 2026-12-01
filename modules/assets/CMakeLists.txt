add_library(StratiumEngine.Assets STATIC
    src/AssetManager.cpp
    include/StratiumEngine/Assets/AssetManager.hpp
)
add_library(Stratium::Assets ALIAS StratiumEngine.Assets)

target_include_directories(StratiumEngine.Assets PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Assets PUBLIC cxx_std_20)

if(BUILD_TESTING)
    add_executable(StratiumEngine.Assets.Tests
        tests/AssetManagerTests.cpp
    )
    target_link_libraries(StratiumEngine.Assets.Tests PRIVATE Stratium::Assets)
    stratium_copy_mingw_runtime(StratiumEngine.Assets.Tests)
    add_test(NAME StratiumEngine.Assets.Tests COMMAND StratiumEngine.Assets.Tests)
endif()
