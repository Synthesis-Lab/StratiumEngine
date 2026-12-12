add_library(StratiumEngine.ECS INTERFACE)
add_library(Stratium::ECS ALIAS StratiumEngine.ECS)

target_include_directories(StratiumEngine.ECS INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_sources(StratiumEngine.ECS INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include/StratiumEngine/ECS/DeferredCommands.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/StratiumEngine/ECS/ECS.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/StratiumEngine/ECS/Entity.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/StratiumEngine/ECS/Registry.hpp"
)

target_compile_features(StratiumEngine.ECS INTERFACE cxx_std_20)

if(BUILD_TESTING)
    add_executable(StratiumEngine.ECS.Tests
        tests/RegistryTests.cpp
    )
    target_link_libraries(StratiumEngine.ECS.Tests PRIVATE Stratium::ECS)
    stratium_copy_mingw_runtime(StratiumEngine.ECS.Tests)
    add_test(NAME StratiumEngine.ECS.Tests COMMAND StratiumEngine.ECS.Tests)
endif()
