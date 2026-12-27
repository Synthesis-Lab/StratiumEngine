set(STRATIUM_LUA_BACKEND "AUTO" CACHE STRING
    "Lua runtime backend: AUTO, LUAJIT, or LUA54")
set_property(CACHE STRATIUM_LUA_BACKEND PROPERTY STRINGS AUTO LUAJIT LUA54)
string(TOUPPER "${STRATIUM_LUA_BACKEND}" STRATIUM_LUA_BACKEND_NORMALIZED)

if(NOT STRATIUM_LUA_BACKEND_NORMALIZED MATCHES "^(AUTO|LUAJIT|LUA54)$")
    message(FATAL_ERROR
        "STRATIUM_LUA_BACKEND must be AUTO, LUAJIT, or LUA54.")
endif()

set(_stratium_is_clang_cl OFF)
if(WIN32 AND CMAKE_C_COMPILER_ID STREQUAL "Clang" AND MSVC)
    set(_stratium_is_clang_cl ON)
endif()

set(STRATIUM_LUA_BACKEND_SELECTED "${STRATIUM_LUA_BACKEND_NORMALIZED}")
if(STRATIUM_LUA_BACKEND_NORMALIZED STREQUAL "AUTO")
    if(_stratium_is_clang_cl)
        set(STRATIUM_LUA_BACKEND_SELECTED "LUAJIT")
    else()
        set(STRATIUM_LUA_BACKEND_SELECTED "LUA54")
    endif()
endif()

if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT" AND
   NOT _stratium_is_clang_cl)
    message(FATAL_ERROR
        "The LuaJIT backend requires the Clang-cl toolchain on Windows. "
        "MinGW, GCC, and MSVC (cl.exe) are not supported. "
        "Use Clang-cl or select STRATIUM_LUA_BACKEND=LUA54.")
endif()

if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT")
    FetchContent_Declare(
        LuaJIT
        GIT_REPOSITORY https://github.com/LuaJIT/LuaJIT.git
        GIT_TAG b82d612fe6d4d9901e63cb9fb9d7ddd201b03180
    )
    FetchContent_MakeAvailable(LuaJIT)

    set(_lj_src "${luajit_SOURCE_DIR}/src")
    set(_lj_dasm_dir "${luajit_SOURCE_DIR}/dynasm")
    set(_lj_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/luajit-generated")
    file(MAKE_DIRECTORY "${_lj_gen_dir}/jit")

    set(_lj_arch_raw "${CMAKE_C_COMPILER_ARCHITECTURE_ID}")
    if(NOT _lj_arch_raw)
        set(_lj_arch_raw "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    string(TOLOWER "${_lj_arch_raw}" _lj_arch_lower)

    set(_lj_dasm_flags -D WIN -D JIT -D FFI -D ENDIAN_LE -D FPU)
    set(_lj_buildvm_defs)
    set(_lj_target_extra_flags)
    if(_lj_arch_lower MATCHES "^(arm64|aarch64)$")
        list(APPEND _lj_dasm_flags -D P64)
        set(_lj_dasc "${_lj_src}/vm_arm64.dasc")
        list(APPEND _lj_buildvm_defs "LUAJIT_TARGET=LUAJIT_ARCH_ARM64")
    elseif(_lj_arch_lower MATCHES "^(x64|x86_64|amd64)$" OR
           CMAKE_SIZEOF_VOID_P EQUAL 8)
        list(APPEND _lj_dasm_flags -D P64)
        set(_lj_dasc "${_lj_src}/vm_x64.dasc")
    elseif(_lj_arch_lower MATCHES "^(x86|i[3-6]86|win32)$")
        set(_lj_dasc "${_lj_src}/vm_x86.dasc")
        list(APPEND _lj_target_extra_flags /arch:SSE2)
    else()
        message(FATAL_ERROR
            "Unsupported LuaJIT Windows target architecture: ${_lj_arch_raw}")
    endif()

    set(_lj_common_defs
        _CRT_SECURE_NO_DEPRECATE
        "_CRT_STDIO_INLINE=__declspec(dllexport)__inline"
    )
    set(_lj_all_lib
        lib_base.c lib_math.c lib_bit.c lib_string.c lib_table.c
        lib_io.c lib_os.c lib_package.c lib_debug.c lib_jit.c
        lib_ffi.c lib_buffer.c
    )
    set(_lj_all_lib_paths)
    foreach(_lj_lib_file IN LISTS _lj_all_lib)
        list(APPEND _lj_all_lib_paths "${_lj_src}/${_lj_lib_file}")
    endforeach()
    set(_lj_core_sources
        "${_lj_src}/lj_assert.c"
        "${_lj_src}/lj_gc.c"
        "${_lj_src}/lj_err.c"
        "${_lj_src}/lj_char.c"
        "${_lj_src}/lj_bc.c"
        "${_lj_src}/lj_obj.c"
        "${_lj_src}/lj_buf.c"
        "${_lj_src}/lj_str.c"
        "${_lj_src}/lj_tab.c"
        "${_lj_src}/lj_func.c"
        "${_lj_src}/lj_udata.c"
        "${_lj_src}/lj_meta.c"
        "${_lj_src}/lj_debug.c"
        "${_lj_src}/lj_prng.c"
        "${_lj_src}/lj_state.c"
        "${_lj_src}/lj_dispatch.c"
        "${_lj_src}/lj_vmevent.c"
        "${_lj_src}/lj_vmmath.c"
        "${_lj_src}/lj_strscan.c"
        "${_lj_src}/lj_strfmt.c"
        "${_lj_src}/lj_strfmt_num.c"
        "${_lj_src}/lj_serialize.c"
        "${_lj_src}/lj_lex.c"
        "${_lj_src}/lj_parse.c"
        "${_lj_src}/lj_bcread.c"
        "${_lj_src}/lj_bcwrite.c"
        "${_lj_src}/lj_load.c"
        "${_lj_src}/lj_ir.c"
        "${_lj_src}/lj_opt_mem.c"
        "${_lj_src}/lj_opt_fold.c"
        "${_lj_src}/lj_opt_narrow.c"
        "${_lj_src}/lj_opt_dce.c"
        "${_lj_src}/lj_opt_loop.c"
        "${_lj_src}/lj_opt_split.c"
        "${_lj_src}/lj_opt_sink.c"
        "${_lj_src}/lj_mcode.c"
        "${_lj_src}/lj_snap.c"
        "${_lj_src}/lj_record.c"
        "${_lj_src}/lj_crecord.c"
        "${_lj_src}/lj_ffrecord.c"
        "${_lj_src}/lj_asm.c"
        "${_lj_src}/lj_trace.c"
        "${_lj_src}/lj_gdbjit.c"
        "${_lj_src}/lj_ctype.c"
        "${_lj_src}/lj_cdata.c"
        "${_lj_src}/lj_cconv.c"
        "${_lj_src}/lj_ccall.c"
        "${_lj_src}/lj_ccallback.c"
        "${_lj_src}/lj_carith.c"
        "${_lj_src}/lj_clib.c"
        "${_lj_src}/lj_cparse.c"
        "${_lj_src}/lj_lib.c"
        "${_lj_src}/lj_alloc.c"
        "${_lj_src}/lj_api.c"
        "${_lj_src}/lj_profile.c"
        "${_lj_src}/lib_aux.c"
        "${_lj_src}/lib_base.c"
        "${_lj_src}/lib_math.c"
        "${_lj_src}/lib_bit.c"
        "${_lj_src}/lib_string.c"
        "${_lj_src}/lib_table.c"
        "${_lj_src}/lib_io.c"
        "${_lj_src}/lib_os.c"
        "${_lj_src}/lib_package.c"
        "${_lj_src}/lib_debug.c"
        "${_lj_src}/lib_jit.c"
        "${_lj_src}/lib_ffi.c"
        "${_lj_src}/lib_buffer.c"
        "${_lj_src}/lib_init.c"
    )

    find_package(Git QUIET)
    set(_lj_relver_txt "${_lj_gen_dir}/luajit_relver.txt")
    set(_lj_luajit_h "${_lj_gen_dir}/luajit.h")
    set(_lj_buildvm_arch_h "${_lj_gen_dir}/buildvm_arch.h")
    set(_lj_vm_obj "${_lj_gen_dir}/lj_vm.obj")
    set(_lj_bcdef_h "${_lj_gen_dir}/lj_bcdef.h")
    set(_lj_ffdef_h "${_lj_gen_dir}/lj_ffdef.h")
    set(_lj_libdef_h "${_lj_gen_dir}/lj_libdef.h")
    set(_lj_recdef_h "${_lj_gen_dir}/lj_recdef.h")
    set(_lj_vmdef_lua "${_lj_gen_dir}/jit/vmdef.lua")
    set(_lj_folddef_h "${_lj_gen_dir}/lj_folddef.h")

    if(EXISTS "${luajit_SOURCE_DIR}/.git" AND GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${luajit_SOURCE_DIR}"
                show -s --format=%ct
            OUTPUT_VARIABLE _lj_relver_value
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE _lj_relver_result
        )
    endif()
    if(NOT _lj_relver_value AND EXISTS "${luajit_SOURCE_DIR}/.relver")
        file(READ "${luajit_SOURCE_DIR}/.relver" _lj_relver_value)
        string(STRIP "${_lj_relver_value}" _lj_relver_value)
    endif()
    if(NOT _lj_relver_value)
        message(FATAL_ERROR
            "Could not determine LuaJIT rolling release version.")
    endif()
    file(WRITE "${_lj_relver_txt}" "${_lj_relver_value}\n")

    add_executable(StratiumEngine.LuaJIT.MiniLua
        "${_lj_src}/host/minilua.c"
    )
    target_compile_definitions(StratiumEngine.LuaJIT.MiniLua PRIVATE
        ${_lj_common_defs}
    )
    target_compile_options(StratiumEngine.LuaJIT.MiniLua PRIVATE
        /O2 /W3 ${_lj_target_extra_flags}
    )

    add_custom_command(
        OUTPUT "${_lj_buildvm_arch_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.MiniLua>"
            "${_lj_dasm_dir}/dynasm.lua"
            -LN ${_lj_dasm_flags}
            -o "${_lj_buildvm_arch_h}"
            "${_lj_dasc}"
        DEPENDS
            StratiumEngine.LuaJIT.MiniLua
            "${_lj_dasm_dir}/dynasm.lua"
            "${_lj_dasc}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${_lj_luajit_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.MiniLua>"
            "${_lj_src}/host/genversion.lua"
            "${_lj_src}/luajit_rolling.h"
            "${_lj_relver_txt}"
            "${_lj_luajit_h}"
        DEPENDS
            StratiumEngine.LuaJIT.MiniLua
            "${_lj_src}/host/genversion.lua"
            "${_lj_src}/luajit_rolling.h"
            "${_lj_relver_txt}"
        VERBATIM
    )

    add_executable(StratiumEngine.LuaJIT.BuildVM
        "${_lj_src}/host/buildvm.c"
        "${_lj_src}/host/buildvm_asm.c"
        "${_lj_src}/host/buildvm_fold.c"
        "${_lj_src}/host/buildvm_lib.c"
        "${_lj_src}/host/buildvm_peobj.c"
        "${_lj_buildvm_arch_h}"
        "${_lj_luajit_h}"
    )
    target_include_directories(StratiumEngine.LuaJIT.BuildVM PRIVATE
        "${_lj_gen_dir}"
        "${_lj_src}"
        "${_lj_dasm_dir}"
    )
    target_compile_definitions(StratiumEngine.LuaJIT.BuildVM PRIVATE
        ${_lj_common_defs}
        ${_lj_buildvm_defs}
    )
    target_compile_options(StratiumEngine.LuaJIT.BuildVM PRIVATE
        /O2 /W3 ${_lj_target_extra_flags}
    )
    set_source_files_properties(
        "${_lj_src}/host/buildvm.c"
        "${_lj_src}/host/buildvm_asm.c"
        "${_lj_src}/host/buildvm_fold.c"
        "${_lj_src}/host/buildvm_lib.c"
        "${_lj_src}/host/buildvm_peobj.c"
        PROPERTIES OBJECT_DEPENDS "${_lj_buildvm_arch_h};${_lj_luajit_h}"
    )

    add_custom_command(
        OUTPUT "${_lj_vm_obj}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m peobj -o "${_lj_vm_obj}"
        DEPENDS StratiumEngine.LuaJIT.BuildVM
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_bcdef_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m bcdef -o "${_lj_bcdef_h}" ${_lj_all_lib}
        DEPENDS StratiumEngine.LuaJIT.BuildVM ${_lj_all_lib_paths}
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_ffdef_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m ffdef -o "${_lj_ffdef_h}" ${_lj_all_lib}
        DEPENDS StratiumEngine.LuaJIT.BuildVM ${_lj_all_lib_paths}
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_libdef_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m libdef -o "${_lj_libdef_h}" ${_lj_all_lib}
        DEPENDS StratiumEngine.LuaJIT.BuildVM ${_lj_all_lib_paths}
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_recdef_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m recdef -o "${_lj_recdef_h}" ${_lj_all_lib}
        DEPENDS StratiumEngine.LuaJIT.BuildVM ${_lj_all_lib_paths}
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_vmdef_lua}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m vmdef -o "${_lj_vmdef_lua}" ${_lj_all_lib}
        DEPENDS StratiumEngine.LuaJIT.BuildVM ${_lj_all_lib_paths}
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${_lj_folddef_h}"
        COMMAND "$<TARGET_FILE:StratiumEngine.LuaJIT.BuildVM>"
            -m folddef -o "${_lj_folddef_h}" lj_opt_fold.c
        DEPENDS StratiumEngine.LuaJIT.BuildVM "${_lj_src}/lj_opt_fold.c"
        WORKING_DIRECTORY "${_lj_src}"
        VERBATIM
    )

    set(_lj_generated_headers
        "${_lj_luajit_h}"
        "${_lj_bcdef_h}"
        "${_lj_ffdef_h}"
        "${_lj_libdef_h}"
        "${_lj_recdef_h}"
        "${_lj_folddef_h}"
    )
    set_source_files_properties(
        ${_lj_generated_headers}
        "${_lj_vmdef_lua}"
        "${_lj_vm_obj}"
        PROPERTIES GENERATED TRUE
    )
    set_source_files_properties(
        "${_lj_vm_obj}"
        PROPERTIES EXTERNAL_OBJECT TRUE
    )
    set_source_files_properties(
        ${_lj_core_sources}
        PROPERTIES OBJECT_DEPENDS "${_lj_generated_headers}"
    )

    add_library(StratiumEngine.LuaJIT SHARED
        ${_lj_core_sources}
        ${_lj_generated_headers}
        "${_lj_vmdef_lua}"
        "${_lj_vm_obj}"
    )
    set_target_properties(StratiumEngine.LuaJIT PROPERTIES
        OUTPUT_NAME "lua51"
        LINKER_LANGUAGE C
    )
    target_include_directories(StratiumEngine.LuaJIT
        PUBLIC "${_lj_gen_dir}" "${_lj_src}"
    )
    target_compile_definitions(StratiumEngine.LuaJIT PRIVATE
        ${_lj_common_defs}
        LUA_BUILD_AS_DLL
    )
    target_compile_options(StratiumEngine.LuaJIT PRIVATE
        /O2 /W3 ${_lj_target_extra_flags}
    )
    set(STRATIUM_LUA_RUNTIME_TARGET StratiumEngine.LuaJIT)
    set(STRATIUM_LUA_BUILD_TARGET "")
    set(STRATIUM_LUA_RUNTIME_DLL "")
    set(STRATIUM_LUA_RUNTIME_NAME "LuaJIT 2.1 (Lua 5.1 API, Clang-cl)")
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

add_library(StratiumEngine.DubsarRuntime STATIC
    src/DubsarCAbi.cpp
    src/DubsarCAbi.hpp
    src/DubsarRuntime.cpp
    include/StratiumEngine/Scripting/DubsarCAbi.h
    include/StratiumEngine/Scripting/DubsarRuntime.hpp
)
add_library(Stratium::DubsarRuntime ALIAS StratiumEngine.DubsarRuntime)
if(STRATIUM_LUA_BACKEND_SELECTED STREQUAL "LUAJIT")
    target_compile_definitions(StratiumEngine.DubsarRuntime PRIVATE
        STRATIUM_SCRIPTING_LUAJIT=1)
endif()
target_include_directories(StratiumEngine.DubsarRuntime PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(StratiumEngine.DubsarRuntime PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.DubsarRuntime
    PUBLIC Stratium::Core
    PRIVATE Stratium::Input ${STRATIUM_LUA_RUNTIME_TARGET})
if(STRATIUM_LUA_BUILD_TARGET)
    add_dependencies(StratiumEngine.DubsarRuntime ${STRATIUM_LUA_BUILD_TARGET})
endif()

add_library(StratiumEngine.Scripting STATIC
    src/LuaCApi.cpp
    src/LuaCApi.hpp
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
    PRIVATE Stratium::Assets Stratium::Graphics ${STRATIUM_LUA_RUNTIME_TARGET})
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
    stratium_copy_lua_runtime(StratiumEngine.Scripting.Tests)
    add_test(NAME StratiumEngine.Scripting.Tests
        COMMAND StratiumEngine.Scripting.Tests)
endif()
