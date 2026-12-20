cmake_minimum_required(VERSION 3.21)

project(StratiumEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

if(MSVC)
    add_compile_options(/EHsc /utf-8 /bigobj)
endif()

function(stratium_copy_mingw_runtime target)
    if(MINGW)
        get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_dll IN ITEMS
                libgcc_s_seh-1.dll
                libstdc++-6.dll
                libwinpthread-1.dll
                libatomic-1.dll)
            execute_process(
                COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=${runtime_dll}"
                OUTPUT_VARIABLE runtime_path
                OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE compiler_result
            )
            if(NOT IS_ABSOLUTE "${runtime_path}" OR NOT EXISTS "${runtime_path}")
                set(runtime_path "${compiler_bin}/${runtime_dll}")
            endif()
            if(compiler_result EQUAL 0 AND EXISTS "${runtime_path}")
                add_custom_command(TARGET "${target}" POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${runtime_path}"
                        "$<TARGET_FILE_DIR:${target}>"
                    VERBATIM
                )
            endif()
        endforeach()
    endif()
endfunction()

if(NOT WIN32)
    message(FATAL_ERROR
        "Stratium Engine is currently focused on Windows. "
        "Linux and macOS support will be added in a later development phase.")
endif()
set(STRATIUM_PLATFORM_DEFINITION STRATIUM_PLATFORM_WINDOWS)

include(FetchContent)

option(STRATIUM_BUILD_EDITOR
    "Build the Editor for maintenance and regression testing" OFF)

set(STRATIUM_VULKAN_SDK_ROOT "" CACHE PATH
    "Optional Vulkan SDK root used to find glslc for shader recompilation")
if(NOT STRATIUM_VULKAN_SDK_ROOT AND DEFINED ENV{VULKAN_SDK})
    set(STRATIUM_VULKAN_SDK_ROOT "$ENV{VULKAN_SDK}" CACHE PATH
        "Optional Vulkan SDK root used to find glslc for shader recompilation" FORCE)
endif()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.4.20
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3)

set(SDLIMAGE_INSTALL OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TESTS OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_VENDORED ON CACHE BOOL "" FORCE)
set(SDLIMAGE_BACKEND_STB ON CACHE BOOL "" FORCE)
set(SDLIMAGE_JPG ON CACHE BOOL "" FORCE)
set(SDLIMAGE_JPG_SAVE ON CACHE BOOL "" FORCE)
set(SDLIMAGE_AVIF OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_GIF OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_JXL OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_LBM OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_PCX OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_PNG OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_PNM OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_QOI OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_SVG OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TGA OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TIF OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_WEBP OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_XCF OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_XPM OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_XV OFF CACHE BOOL "" FORCE)
if(DEFINED BUILD_SHARED_LIBS)
    set(_stratium_build_shared_libs "${BUILD_SHARED_LIBS}")
    set(_stratium_restore_build_shared_libs ON)
endif()
set(BUILD_SHARED_LIBS OFF)
FetchContent_Declare(
    SDL3_image
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_image.git
    GIT_TAG release-3.2.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3_image)
if(_stratium_restore_build_shared_libs)
    set(BUILD_SHARED_LIBS "${_stratium_build_shared_libs}")
else()
    unset(BUILD_SHARED_LIBS)
endif()
unset(_stratium_build_shared_libs)
unset(_stratium_restore_build_shared_libs)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(glm)

set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(USE_AVX512 OFF CACHE BOOL "" FORCE)
if(MSVC)
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(
    JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.3.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

set(BOX2D_BUILD_TESTBED OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX2D_BUILD_TESTS OFF CACHE BOOL "" FORCE)
# Box2D 2.4.1 declares a pre-3.10 minimum. Apply this project's supported
# baseline to the dependency without editing its fetched source.
set(CMAKE_POLICY_VERSION_MINIMUM 3.21)
FetchContent_Declare(
    Box2D
    GIT_REPOSITORY https://github.com/erincatto/box2d.git
    GIT_TAG v2.4.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Box2D)
unset(CMAKE_POLICY_VERSION_MINIMUM)

set(_stratium_build_testing "${BUILD_TESTING}")
set(BUILD_TESTING OFF)
set(CMAKE_POLICY_VERSION_MINIMUM 3.21)
set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    Ogg
    GIT_REPOSITORY https://github.com/xiph/ogg.git
    GIT_TAG v1.3.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Ogg)
set(BUILD_TESTING "${_stratium_build_testing}")
set(OGG_INCLUDE_DIR "${ogg_SOURCE_DIR}/include")
set(OGG_LIBRARY ogg)
set(_stratium_vorbis_exclude_from_all)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
    list(APPEND _stratium_vorbis_exclude_from_all EXCLUDE_FROM_ALL)
endif()
FetchContent_Declare(
    Vorbis
    GIT_REPOSITORY https://github.com/xiph/vorbis.git
    GIT_TAG v1.3.7
    GIT_SHALLOW TRUE
    ${_stratium_vorbis_exclude_from_all}
)
unset(_stratium_vorbis_exclude_from_all)
set(_stratium_warn_on_absolute_install_destination
    "${CMAKE_WARN_ON_ABSOLUTE_INSTALL_DESTINATION}")
set(CMAKE_WARN_ON_ABSOLUTE_INSTALL_DESTINATION OFF)
FetchContent_MakeAvailable(Vorbis)
set(CMAKE_WARN_ON_ABSOLUTE_INSTALL_DESTINATION
    "${_stratium_warn_on_absolute_install_destination}")
unset(_stratium_warn_on_absolute_install_destination)
unset(CMAKE_POLICY_VERSION_MINIMUM)

FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.26
    GIT_SHALLOW TRUE
)
set(MINIAUDIO_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(MINIAUDIO_NO_EXTRA_NODES ON CACHE BOOL "" FORCE)
set(MINIAUDIO_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(miniaudio)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

if(STRATIUM_BUILD_EDITOR)
    set(TOMLPLUSPLUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(TOMLPLUSPLUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        tomlplusplus
        GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
        GIT_TAG v3.4.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(tomlplusplus)
endif()

add_subdirectory(modules/graphics)
add_subdirectory(modules/input)
add_subdirectory(modules/physics)
add_subdirectory(modules/audio)
add_subdirectory(modules/ecs)
FetchContent_Declare(
    cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG v1.14
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(cgltf)
add_subdirectory(modules/assets)
add_subdirectory(modules/core)
add_subdirectory(modules/scripting)
add_subdirectory(modules/runtime)
add_subdirectory(modules/filesystem)

option(STRATIUM_BUILD_EDITOR_BACKEND_DEMO
    "Build the optional Dear ImGui SDL3/SDL_GPU backend validation app" OFF)
if(STRATIUM_BUILD_EDITOR OR STRATIUM_BUILD_EDITOR_BACKEND_DEMO)
    FetchContent_Declare(
        DearImGuiDocking
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.5-docking
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(DearImGuiDocking)

    add_library(StratiumDearImGui STATIC
        "${dearimguidocking_SOURCE_DIR}/imgui.cpp"
        "${dearimguidocking_SOURCE_DIR}/imgui_draw.cpp"
        "${dearimguidocking_SOURCE_DIR}/imgui_tables.cpp"
        "${dearimguidocking_SOURCE_DIR}/imgui_widgets.cpp"
        "${dearimguidocking_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${dearimguidocking_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp"
    )
    target_include_directories(StratiumDearImGui PUBLIC
        "${dearimguidocking_SOURCE_DIR}"
        "${dearimguidocking_SOURCE_DIR}/backends"
    )
    target_link_libraries(StratiumDearImGui PUBLIC SDL3::SDL3)
endif()

if(STRATIUM_BUILD_EDITOR)
    add_subdirectory(modules/editor)
endif()

option(STRATIUM_BUILD_EXAMPLES "Build Stratium Engine examples" ON)
if(STRATIUM_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
