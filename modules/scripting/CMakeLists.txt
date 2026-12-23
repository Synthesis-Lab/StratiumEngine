set(STRATIUM_LUA_BACKEND "AUTO" CACHE STRING
    "Lua runtime backend: AUTO, LUAJIT, or LUA54")
set_property(CACHE STRATIUM_LUA_BACKEND PROPERTY STRINGS AUTO LUAJIT LUA54)
string(TOUPPER "${STRATIUM_LUA_BACKEND}" STRATIUM_LUA_BACKEND_NORMALIZED)

if(NOT STRATIUM_LUA_BACKEND_NORMALIZED MATCHES "^(AUTO|LUAJIT|LUA54)$")
    message(FATAL_ERROR
        "STRATIUM_LUA_BACKEND must be AUTO, LUAJIT, or LUA54.")
endif()

if(MINGW)
    get_filename_component(_stratium_mingw_bin "${CMAKE_C_COMPILER}" DIRECTORY)
    find_program(STRATIUM_MINGW_MAKE_EXECUTABLE
        NAMES mingw32-make
        HINTS "${_stratium_mingw_bin}")
    find_program(STRATIUM_POSIX_SHELL_EXECUTABLE
        NAMES sh.exe bash.exe
        HINTS
            "$ENV{ProgramFiles}/Git/bin"
            "$ENV{ProgramFiles}/Git/usr/bin"
            "$ENV{ProgramW6432}/Git/bin"
            "$ENV{ProgramW6432}/Git/usr/bin"
    )
endif()

set(STRATIUM_LUA_BACKEND_SELECTED "${STRATIUM_LUA_BACKEND_NORMALIZED}")
if(STRATIUM_LUA_BACKEND_NORMALIZED STREQUAL "AUTO")
    if(MINGW AND STRATIUM_MINGW_MAKE_EXECUTABLE AND STRATIUM_POSIX_SHELL_EXECUTABLE)
        set(STRATIUM_LUA_BACKEND_SELECTED "LUAJIT")
    else()
        set(STRATIUM_LUA_BACKEND_SELECTED "LUA54")
    endif()
endif()

if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT" AND NOT MINGW)
    message(FATAL_ERROR
        "The LuaJIT backend currently requires the MinGW toolchain. "
        "Use STRATIUM_LUA_BACKEND=LUA54 with this compiler.")
endif()

FetchContent_Declare(
    sol2
    GIT_REPOSITORY https://github.com/ThePhD/sol2.git
    GIT_TAG v3.5.0
    GIT_SHALLOW TRUE
    # Stratium consumes sol2 headers only; do not configure its standalone project.
    SOURCE_SUBDIR stratium-headers-only
)
FetchContent_MakeAvailable(sol2)

add_library(StratiumEngine.sol2 INTERFACE)
add_library(Stratium::sol2 ALIAS StratiumEngine.sol2)
target_include_directories(StratiumEngine.sol2 INTERFACE
    "${sol2_SOURCE_DIR}/include"
)
target_compile_features(StratiumEngine.sol2 INTERFACE cxx_std_17)

if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT")
    if(NOT STRATIUM_MINGW_MAKE_EXECUTABLE)
        message(FATAL_ERROR
            "LuaJIT requires mingw32-make. Install it or select LUA54.")
    endif()
    if(NOT STRATIUM_POSIX_SHELL_EXECUTABLE)
        message(FATAL_ERROR
            "LuaJIT's MinGW build requires a POSIX shell and utilities "
            "(for example Git for Windows). Install Git for Windows or select LUA54.")
    endif()

    FetchContent_Declare(
        LuaJIT
        GIT_REPOSITORY https://github.com/LuaJIT/LuaJIT.git
        GIT_TAG b82d612fe6d4d9901e63cb9fb9d7ddd201b03180
    )
    FetchContent_MakeAvailable(LuaJIT)

    set(_stratium_luajit_dll "${luajit_SOURCE_DIR}/src/lua51.dll")
    set(_stratium_luajit_implib "${luajit_SOURCE_DIR}/src/libluajit-5.1.dll.a")
    get_filename_component(_stratium_shell_bin "${STRATIUM_POSIX_SHELL_EXECUTABLE}" DIRECTORY)
    get_filename_component(_stratium_shell_parent "${_stratium_shell_bin}" DIRECTORY)
    set(_stratium_luajit_build_path "${_stratium_mingw_bin};${_stratium_shell_bin};$ENV{PATH}")
    if(EXISTS "${_stratium_shell_parent}/usr/bin")
        set(_stratium_luajit_build_path
            "${_stratium_mingw_bin};${_stratium_shell_parent}/usr/bin;${_stratium_shell_bin};$ENV{PATH}")
    endif()
    add_custom_command(
        OUTPUT "${_stratium_luajit_dll}"
        COMMAND "${CMAKE_COMMAND}" -E env
            "PATH=${_stratium_luajit_build_path}"
            "${STRATIUM_MINGW_MAKE_EXECUTABLE}"
            -C "${luajit_SOURCE_DIR}/src"
            "SHELL=${STRATIUM_POSIX_SHELL_EXECUTABLE}"
            OS=Windows
            HOST_MSYS=mingw
            "CC=${CMAKE_C_COMPILER}"
            "HOST_CC=${CMAKE_C_COMPILER}"
            BUILDMODE=dynamic
        WORKING_DIRECTORY "${luajit_SOURCE_DIR}/src"
        DEPENDS
            "${luajit_SOURCE_DIR}/src/Makefile"
            "${luajit_SOURCE_DIR}/dynasm/dynasm.lua"
        BYPRODUCTS "${_stratium_luajit_implib}"
        VERBATIM
    )
    add_custom_target(StratiumLuaJITBuild
        DEPENDS "${_stratium_luajit_dll}" "${_stratium_luajit_implib}")
    add_library(StratiumEngine.LuaJIT SHARED IMPORTED GLOBAL)
    set_target_properties(StratiumEngine.LuaJIT PROPERTIES
        IMPORTED_LOCATION "${_stratium_luajit_dll}"
        IMPORTED_IMPLIB "${_stratium_luajit_implib}"
        INTERFACE_INCLUDE_DIRECTORIES "${luajit_SOURCE_DIR}/src"
    )
    set(STRATIUM_LUA_RUNTIME_TARGET StratiumEngine.LuaJIT)
    set(STRATIUM_LUA_BUILD_TARGET StratiumLuaJITBuild)
    set(STRATIUM_LUA_RUNTIME_DLL "${_stratium_luajit_dll}")
    set(STRATIUM_LUA_RUNTIME_NAME "LuaJIT 2.1 (Lua 5.1 API)")
else()
    FetchContent_Declare(
        Lua54
        GIT_REPOSITORY https://github.com/lua/lua.git
        GIT_TAG v5.4.8
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Lua54)

    file(GLOB _stratium_lua54_sources CONFIGURE_DEPENDS
        "${lua54_SOURCE_DIR}/*.c")
    list(FILTER _stratium_lua54_sources EXCLUDE REGEX "/(lua|luac|onelua)\\.c$")
    add_library(StratiumEngine.Lua54 STATIC ${_stratium_lua54_sources})
    target_include_directories(StratiumEngine.Lua54 PUBLIC "${lua54_SOURCE_DIR}")
    if(MINGW)
        target_link_libraries(StratiumEngine.Lua54 PUBLIC m)
    endif()
    set(STRATIUM_LUA_RUNTIME_TARGET StratiumEngine.Lua54)
    set(STRATIUM_LUA_RUNTIME_NAME "Lua 5.4.8")
endif()

message(STATUS "Stratium scripting runtime: ${STRATIUM_LUA_RUNTIME_NAME}")

add_library(StratiumEngine.Scripting STATIC
    src/ScriptEngine.cpp
    src/ScriptEngineAssetsBindings.cpp
    src/ScriptEngineAssetsBindings.hpp
    src/ScriptEngineAudioBindings.cpp
    src/ScriptEngineAudioBindings.hpp
    src/ScriptEngineGraphicsBindings.cpp
    src/ScriptEngineGraphicsBindings.hpp
    src/ScriptEngineModelState.hpp
    src/ScriptEnginePhysicsBindings.cpp
    src/ScriptEnginePhysicsBindings.hpp
    src/ScriptEngineSystemBindings.cpp
    src/ScriptEngineSystemBindings.hpp
    src/ScriptEngineWorldBindings.cpp
    src/ScriptEngineWorldBindings.hpp
    include/StratiumEngine/Scripting/ScriptEngine.hpp
)
add_library(Stratium::Scripting ALIAS StratiumEngine.Scripting)
if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT")
    target_compile_definitions(StratiumEngine.Scripting PRIVATE
        STRATIUM_SCRIPTING_LUAJIT=1)
endif()
target_include_directories(StratiumEngine.Scripting PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(StratiumEngine.Scripting PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Scripting
    PUBLIC Stratium::Core
    PRIVATE Stratium::Assets Stratium::Graphics Stratium::sol2
        ${STRATIUM_LUA_RUNTIME_TARGET})
if(STRATIUM_LUA_BUILD_TARGET)
    add_dependencies(StratiumEngine.Scripting ${STRATIUM_LUA_BUILD_TARGET})
endif()

if(BUILD_TESTING)
    add_executable(StratiumEngine.Scripting.Tests
        tests/ScriptEngineTests.cpp)
    target_link_libraries(StratiumEngine.Scripting.Tests PRIVATE Stratium::Scripting)
    target_compile_definitions(StratiumEngine.Scripting.Tests PRIVATE
        STRATIUM_LUA_2D_SAMPLE_DIR="${CMAKE_SOURCE_DIR}/examples/lua-2d"
        STRATIUM_LUA_3D_SAMPLE_DIR="${CMAKE_SOURCE_DIR}/examples/lua-3d"
    )
    stratium_copy_mingw_runtime(StratiumEngine.Scripting.Tests)
    if(STRATIUM_LUA_RUNTIME_DLL)
        add_custom_command(TARGET StratiumEngine.Scripting.Tests POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${STRATIUM_LUA_RUNTIME_DLL}"
                "$<TARGET_FILE_DIR:StratiumEngine.Scripting.Tests>")
    endif()
    add_test(NAME StratiumEngine.Scripting.Tests
        COMMAND StratiumEngine.Scripting.Tests)
endif()
