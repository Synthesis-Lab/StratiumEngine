cmake_minimum_required(VERSION 3.21)

project(StratiumEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(STRATIUM_VULKAN_SDK_ROOT "" CACHE PATH
    "Vulkan SDK root containing Include and Lib directories")
if(NOT STRATIUM_VULKAN_SDK_ROOT)
    if(DEFINED ENV{VULKAN_SDK})
        set(STRATIUM_VULKAN_SDK_ROOT "$ENV{VULKAN_SDK}" CACHE PATH
            "Vulkan SDK root containing Include and Lib directories" FORCE)
    elseif(WIN32 AND EXISTS "C:/VulkanSDK/1.4.363.1/Include/vulkan/vulkan.h")
        set(STRATIUM_VULKAN_SDK_ROOT "C:/VulkanSDK/1.4.363.1" CACHE PATH
            "Vulkan SDK root containing Include and Lib directories" FORCE)
    endif()
endif()

if(NOT WIN32)
    message(FATAL_ERROR
        "Stratium Engine is currently focused on Windows. "
        "Linux and macOS support will be added in a later development phase.")
endif()
set(STRATIUM_PLATFORM_DEFINITION STRATIUM_PLATFORM_WINDOWS)

find_package(SDL3 CONFIG QUIET)
if(NOT TARGET SDL3::SDL3)
    find_path(STRATIUM_SDL3_INCLUDE_DIR
        NAMES SDL3/SDL.h
        HINTS
            "${STRATIUM_VULKAN_SDK_ROOT}/Include"
            "${STRATIUM_VULKAN_SDK_ROOT}/include"
    )
    if(NOT STRATIUM_SDL3_INCLUDE_DIR)
        message(FATAL_ERROR
            "SDL3 headers not found. Set SDL3_DIR to an SDL3 CMake package, "
            "STRATIUM_SDL3_INCLUDE_DIR to the directory containing SDL3/SDL.h, "
            "or STRATIUM_VULKAN_SDK_ROOT to the SDK root.")
    endif()
endif()

find_package(glm CONFIG QUIET)
if(NOT TARGET glm::glm)
    find_path(STRATIUM_GLM_INCLUDE_DIR
        NAMES glm/glm.hpp
        HINTS
            "${STRATIUM_VULKAN_SDK_ROOT}/Include"
            "${STRATIUM_VULKAN_SDK_ROOT}/include"
    )
    if(NOT STRATIUM_GLM_INCLUDE_DIR)
        message(FATAL_ERROR
            "GLM headers not found. Set STRATIUM_GLM_INCLUDE_DIR to the "
            "directory containing glm/glm.hpp or STRATIUM_VULKAN_SDK_ROOT.")
    endif()
endif()

if(NOT TARGET SDL3::SDL3)
    if(WIN32)
        find_library(STRATIUM_SDL3_LIBRARY_RELEASE
            NAMES SDL3
            HINTS
                "${STRATIUM_VULKAN_SDK_ROOT}/Lib"
                "${STRATIUM_VULKAN_SDK_ROOT}/lib"
        )
        find_library(STRATIUM_SDL3_LIBRARY_DEBUG
            NAMES SDL3d
            HINTS
                "${STRATIUM_VULKAN_SDK_ROOT}/Lib"
                "${STRATIUM_VULKAN_SDK_ROOT}/lib"
        )
        find_file(STRATIUM_SDL3_DLL_RELEASE
            NAMES SDL3.dll
            HINTS "${STRATIUM_VULKAN_SDK_ROOT}/Bin"
        )
        find_file(STRATIUM_SDL3_DLL_DEBUG
            NAMES SDL3d.dll
            HINTS "${STRATIUM_VULKAN_SDK_ROOT}/Bin"
        )
        if(NOT STRATIUM_SDL3_LIBRARY_RELEASE OR NOT STRATIUM_SDL3_DLL_RELEASE)
            message(FATAL_ERROR
                "SDL3 library not found under ${STRATIUM_VULKAN_SDK_ROOT}/Lib "
                "and ${STRATIUM_VULKAN_SDK_ROOT}/Bin.")
        endif()
        if(NOT STRATIUM_SDL3_LIBRARY_DEBUG)
            set(STRATIUM_SDL3_LIBRARY_DEBUG "${STRATIUM_SDL3_LIBRARY_RELEASE}")
        endif()
        if(NOT STRATIUM_SDL3_DLL_DEBUG)
            set(STRATIUM_SDL3_DLL_DEBUG "${STRATIUM_SDL3_DLL_RELEASE}")
        endif()

        add_library(SDL3::SDL3 SHARED IMPORTED GLOBAL)
        set_target_properties(SDL3::SDL3 PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${STRATIUM_SDL3_INCLUDE_DIR}"
            IMPORTED_CONFIGURATIONS "DEBUG;RELEASE"
            IMPORTED_IMPLIB_DEBUG "${STRATIUM_SDL3_LIBRARY_DEBUG}"
            IMPORTED_LOCATION_DEBUG "${STRATIUM_SDL3_DLL_DEBUG}"
            IMPORTED_IMPLIB_RELEASE "${STRATIUM_SDL3_LIBRARY_RELEASE}"
            IMPORTED_LOCATION_RELEASE "${STRATIUM_SDL3_DLL_RELEASE}"
            MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release
            MAP_IMPORTED_CONFIG_MINSIZEREL Release
        )
    else()
        find_package(SDL3 CONFIG QUIET)
        if(NOT TARGET SDL3::SDL3)
            find_library(STRATIUM_SDL3_LIBRARY
                NAMES SDL3
                HINTS
                    "${STRATIUM_VULKAN_SDK_ROOT}/Lib"
                    "${STRATIUM_VULKAN_SDK_ROOT}/lib"
                    "${STRATIUM_VULKAN_SDK_ROOT}/lib64"
            )
            if(NOT STRATIUM_SDL3_LIBRARY)
                message(FATAL_ERROR
                    "SDL3 library not found. Install SDL3 or set "
                    "SDL3_DIR/STRATIUM_VULKAN_SDK_ROOT.")
            endif()
            add_library(SDL3::SDL3 UNKNOWN IMPORTED GLOBAL)
            set_target_properties(SDL3::SDL3 PROPERTIES
                IMPORTED_LOCATION "${STRATIUM_SDL3_LIBRARY}"
                INTERFACE_INCLUDE_DIRECTORIES "${STRATIUM_SDL3_INCLUDE_DIR}"
            )
        endif()
    endif()
endif()

if(NOT TARGET glm::glm)
    add_library(glm::glm INTERFACE IMPORTED GLOBAL)
    set_target_properties(glm::glm PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${STRATIUM_GLM_INCLUDE_DIR}"
    )
endif()

if(STRATIUM_VULKAN_SDK_ROOT)
    set(Vulkan_ROOT "${STRATIUM_VULKAN_SDK_ROOT}")
endif()
find_package(Vulkan REQUIRED)

include(FetchContent)

set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(USE_AVX512 OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.3.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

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

add_subdirectory(StratiumEngine.Graphics)
add_subdirectory(StratiumEngine.Input)
add_subdirectory(StratiumEngine.Physics)
add_subdirectory(StratiumEngine.Audio)
add_subdirectory(StratiumEngine.Core)
