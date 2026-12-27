add_library(StratiumEngine.Runtime STATIC
    src/RuntimeHost.cpp
    include/StratiumEngine/Runtime/RuntimeHost.hpp
)
add_library(Stratium::Runtime ALIAS StratiumEngine.Runtime)

target_include_directories(StratiumEngine.Runtime PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_features(StratiumEngine.Runtime PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Runtime
    PUBLIC Stratium::Core Stratium::Scripting Stratium::DubsarRuntime
    PRIVATE Stratium::DSLCompiler
)

function(stratium_add_runtime_app target_name project_root output_name)
    add_executable(${target_name} src/Main.cpp)
    set_target_properties(${target_name} PROPERTIES
        OUTPUT_NAME "${output_name}"
    )
    file(TO_CMAKE_PATH "${CMAKE_SOURCE_DIR}/${project_root}" runtime_project_root)
    target_compile_definitions(${target_name} PRIVATE
        STRATIUM_RUNTIME_DEFAULT_PROJECT_ROOT="${runtime_project_root}"
    )
    target_link_libraries(${target_name} PRIVATE Stratium::Runtime)
    stratium_copy_mingw_runtime(${target_name})
    stratium_copy_lua_runtime(${target_name})
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(${target_name} ${STRATIUM_LUA_BUILD_TARGET})
    endif()
endfunction()

stratium_add_runtime_app(
    StratiumEngine.Runtime.App.Lua2D "examples/lua-2d" StratiumEngine.Runtime)
stratium_add_runtime_app(
    StratiumEngine.Runtime.App.Lua3D
    "examples/lua-3d" StratiumEngine.Runtime.Lua3D)

if(BUILD_TESTING)
    add_executable(StratiumEngine.Runtime.Tests tests/RuntimeHostTests.cpp)
    target_link_libraries(StratiumEngine.Runtime.Tests PRIVATE
        Stratium::Runtime Stratium::DSLCompiler)
    stratium_copy_mingw_runtime(StratiumEngine.Runtime.Tests)
    stratium_copy_lua_runtime(StratiumEngine.Runtime.Tests)
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(StratiumEngine.Runtime.Tests ${STRATIUM_LUA_BUILD_TARGET})
    endif()
    add_test(NAME StratiumEngine.Runtime.Tests
        COMMAND StratiumEngine.Runtime.Tests)

    add_executable(StratiumEngine.DubsarRuntime.Tests
        "${CMAKE_SOURCE_DIR}/modules/scripting/tests/DubsarRuntimeTests.cpp")
    target_link_libraries(StratiumEngine.DubsarRuntime.Tests PRIVATE
        Stratium::DubsarRuntime Stratium::DSLCompiler Stratium::Input)
    stratium_copy_mingw_runtime(StratiumEngine.DubsarRuntime.Tests)
    stratium_copy_lua_runtime(StratiumEngine.DubsarRuntime.Tests)
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(
            StratiumEngine.DubsarRuntime.Tests ${STRATIUM_LUA_BUILD_TARGET})
    endif()
    add_test(NAME StratiumEngine.DubsarRuntime.Tests
        COMMAND StratiumEngine.DubsarRuntime.Tests)

    add_executable(
        StratiumEngine.Runtime.Model.GPU.Tests
        tests/RuntimeModelGpuTests.cpp)
    target_link_libraries(
        StratiumEngine.Runtime.Model.GPU.Tests PRIVATE Stratium::Runtime)
    stratium_copy_mingw_runtime(StratiumEngine.Runtime.Model.GPU.Tests)
    stratium_copy_lua_runtime(StratiumEngine.Runtime.Model.GPU.Tests)
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(
            StratiumEngine.Runtime.Model.GPU.Tests ${STRATIUM_LUA_BUILD_TARGET})
    endif()
endif()
