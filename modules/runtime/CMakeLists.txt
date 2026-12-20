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
    PUBLIC Stratium::Core Stratium::Scripting
)

add_executable(StratiumEngine.Runtime.App src/Main.cpp)
set_target_properties(StratiumEngine.Runtime.App PROPERTIES
    OUTPUT_NAME StratiumEngine.Runtime
)
target_link_libraries(StratiumEngine.Runtime.App PRIVATE Stratium::Runtime)
stratium_copy_mingw_runtime(StratiumEngine.Runtime.App)
if(STRATIUM_LUA_BUILD_TARGET)
    add_dependencies(StratiumEngine.Runtime.App ${STRATIUM_LUA_BUILD_TARGET})
endif()
if(STRATIUM_LUA_RUNTIME_DLL)
    add_custom_command(TARGET StratiumEngine.Runtime.App POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${STRATIUM_LUA_RUNTIME_DLL}"
            "$<TARGET_FILE_DIR:StratiumEngine.Runtime.App>"
    )
endif()

if(BUILD_TESTING)
    add_executable(StratiumEngine.Runtime.Tests tests/RuntimeHostTests.cpp)
    target_link_libraries(StratiumEngine.Runtime.Tests PRIVATE Stratium::Runtime)
    stratium_copy_mingw_runtime(StratiumEngine.Runtime.Tests)
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(StratiumEngine.Runtime.Tests ${STRATIUM_LUA_BUILD_TARGET})
    endif()
    if(STRATIUM_LUA_RUNTIME_DLL)
        add_custom_command(TARGET StratiumEngine.Runtime.Tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${STRATIUM_LUA_RUNTIME_DLL}"
                "$<TARGET_FILE_DIR:StratiumEngine.Runtime.Tests>"
        )
    endif()
    add_test(NAME StratiumEngine.Runtime.Tests
        COMMAND StratiumEngine.Runtime.Tests)

    add_executable(
        StratiumEngine.Runtime.Model.GPU.Tests
        tests/RuntimeModelGpuTests.cpp)
    target_link_libraries(
        StratiumEngine.Runtime.Model.GPU.Tests PRIVATE Stratium::Runtime)
    stratium_copy_mingw_runtime(StratiumEngine.Runtime.Model.GPU.Tests)
    if(STRATIUM_LUA_BUILD_TARGET)
        add_dependencies(
            StratiumEngine.Runtime.Model.GPU.Tests ${STRATIUM_LUA_BUILD_TARGET})
    endif()
    if(STRATIUM_LUA_RUNTIME_DLL)
        add_custom_command(
            TARGET StratiumEngine.Runtime.Model.GPU.Tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${STRATIUM_LUA_RUNTIME_DLL}"
                "$<TARGET_FILE_DIR:StratiumEngine.Runtime.Model.GPU.Tests>"
        )
    endif()
endif()
add_custom_command(
        TARGET StratiumEngine.Runtime.App POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_SOURCE_DIR}/examples/lua/main.lua"
        "$<TARGET_FILE_DIR:StratiumEngine.Runtime.App>/main.lua"
)
