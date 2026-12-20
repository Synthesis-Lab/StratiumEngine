option(STRATIUM_RECOMPILE_SHADERS
    "Compile GLSL shaders with glslc instead of using checked-in SPIR-V" ON)
if(STRATIUM_RECOMPILE_SHADERS)
    find_program(STRATIUM_GLSLC_EXECUTABLE
        NAMES glslc
        HINTS
            "${STRATIUM_VULKAN_SDK_ROOT}/Bin"
            "$ENV{VULKAN_SDK}/Bin"
    )
endif()

set(STRATIUM_SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(STRATIUM_3D_VERTEX_SHADER "${STRATIUM_SHADER_OUTPUT_DIR}/mesh3d.vert.spv")
set(STRATIUM_3D_FRAGMENT_SHADER "${STRATIUM_SHADER_OUTPUT_DIR}/mesh3d.frag.spv")
set(STRATIUM_2D_VERTEX_SHADER "${STRATIUM_SHADER_OUTPUT_DIR}/mesh2d.vert.spv")
set(STRATIUM_2D_FRAGMENT_SHADER "${STRATIUM_SHADER_OUTPUT_DIR}/mesh2d.frag.spv")

if(STRATIUM_RECOMPILE_SHADERS AND STRATIUM_GLSLC_EXECUTABLE)
    add_custom_command(
        OUTPUT "${STRATIUM_3D_VERTEX_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${STRATIUM_GLSLC_EXECUTABLE}"
            --target-env=vulkan1.0
            -fshader-stage=vert
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh3d.vert"
            -o "${STRATIUM_3D_VERTEX_SHADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh3d.vert"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_3D_FRAGMENT_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${STRATIUM_GLSLC_EXECUTABLE}"
            --target-env=vulkan1.0
            -fshader-stage=frag
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh3d.frag"
            -o "${STRATIUM_3D_FRAGMENT_SHADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh3d.frag"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_2D_VERTEX_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${STRATIUM_GLSLC_EXECUTABLE}"
            --target-env=vulkan1.0
            -fshader-stage=vert
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh2d.vert"
            -o "${STRATIUM_2D_VERTEX_SHADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh2d.vert"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_2D_FRAGMENT_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${STRATIUM_GLSLC_EXECUTABLE}"
            --target-env=vulkan1.0
            -fshader-stage=frag
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh2d.frag"
            -o "${STRATIUM_2D_FRAGMENT_SHADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/mesh2d.frag"
        VERBATIM
    )
else()
    set(STRATIUM_PRECOMPILED_VERTEX_SHADER "${CMAKE_CURRENT_SOURCE_DIR}/shaders/precompiled/mesh3d.vert.spv")
    set(STRATIUM_PRECOMPILED_FRAGMENT_SHADER "${CMAKE_CURRENT_SOURCE_DIR}/shaders/precompiled/mesh3d.frag.spv")
    set(STRATIUM_PRECOMPILED_2D_VERTEX_SHADER "${CMAKE_CURRENT_SOURCE_DIR}/shaders/precompiled/mesh2d.vert.spv")
    set(STRATIUM_PRECOMPILED_2D_FRAGMENT_SHADER "${CMAKE_CURRENT_SOURCE_DIR}/shaders/precompiled/mesh2d.frag.spv")
    foreach(shader IN ITEMS "${STRATIUM_PRECOMPILED_VERTEX_SHADER}" "${STRATIUM_PRECOMPILED_FRAGMENT_SHADER}")
        if(NOT EXISTS "${shader}")
            message(FATAL_ERROR "Missing precompiled shader: ${shader}")
        endif()
    endforeach()
    foreach(shader IN ITEMS "${STRATIUM_PRECOMPILED_2D_VERTEX_SHADER}" "${STRATIUM_PRECOMPILED_2D_FRAGMENT_SHADER}")
        if(NOT EXISTS "${shader}")
            message(FATAL_ERROR "Missing precompiled shader: ${shader}")
        endif()
    endforeach()

    message(STATUS "glslc not found; using checked-in SPIR-V shaders. Install Vulkan SDK to recompile GLSL.")
    add_custom_command(
        OUTPUT "${STRATIUM_3D_VERTEX_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${STRATIUM_PRECOMPILED_VERTEX_SHADER}" "${STRATIUM_3D_VERTEX_SHADER}"
        DEPENDS "${STRATIUM_PRECOMPILED_VERTEX_SHADER}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_3D_FRAGMENT_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${STRATIUM_PRECOMPILED_FRAGMENT_SHADER}" "${STRATIUM_3D_FRAGMENT_SHADER}"
        DEPENDS "${STRATIUM_PRECOMPILED_FRAGMENT_SHADER}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_2D_VERTEX_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${STRATIUM_PRECOMPILED_2D_VERTEX_SHADER}" "${STRATIUM_2D_VERTEX_SHADER}"
        DEPENDS "${STRATIUM_PRECOMPILED_2D_VERTEX_SHADER}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT "${STRATIUM_2D_FRAGMENT_SHADER}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${STRATIUM_SHADER_OUTPUT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${STRATIUM_PRECOMPILED_2D_FRAGMENT_SHADER}" "${STRATIUM_2D_FRAGMENT_SHADER}"
        DEPENDS "${STRATIUM_PRECOMPILED_2D_FRAGMENT_SHADER}"
        VERBATIM
    )
endif()

add_custom_target(StratiumEngine.Graphics.Shaders
    DEPENDS
        "${STRATIUM_3D_VERTEX_SHADER}"
        "${STRATIUM_3D_FRAGMENT_SHADER}"
        "${STRATIUM_2D_VERTEX_SHADER}"
        "${STRATIUM_2D_FRAGMENT_SHADER}"
)

add_library(StratiumEngine.Graphics STATIC
    src/Renderer.cpp
    src/ImageDecoder.cpp
    include/StratiumEngine/Graphics/ImageDecoder.hpp
    include/StratiumEngine/Graphics/Renderer.hpp
    include/StratiumEngine/Graphics/MeshRender.hpp
    include/StratiumEngine/Graphics/MeshRender2D.hpp
    include/StratiumEngine/Graphics/SpriteSheet.hpp
    include/StratiumEngine/Graphics/PerspectiveCamera.hpp
    include/StratiumEngine/Graphics/OrthographicCamera.hpp
    shaders/mesh2d.vert
    shaders/mesh2d.frag
)
add_library(Stratium::Graphics ALIAS StratiumEngine.Graphics)
add_dependencies(StratiumEngine.Graphics StratiumEngine.Graphics.Shaders)

target_include_directories(StratiumEngine.Graphics PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Graphics PUBLIC cxx_std_20)
target_compile_definitions(StratiumEngine.Graphics PUBLIC
    ${STRATIUM_PLATFORM_DEFINITION}
    $<$<CONFIG:Debug>:STRATIUM_DEBUG>
)
target_compile_definitions(StratiumEngine.Graphics PRIVATE
    STRATIUM_3D_VERTEX_SHADER_PATH="${STRATIUM_3D_VERTEX_SHADER}"
    STRATIUM_3D_FRAGMENT_SHADER_PATH="${STRATIUM_3D_FRAGMENT_SHADER}"
    STRATIUM_2D_VERTEX_SHADER_PATH="${STRATIUM_2D_VERTEX_SHADER}"
    STRATIUM_2D_FRAGMENT_SHADER_PATH="${STRATIUM_2D_FRAGMENT_SHADER}"
)

target_link_libraries(StratiumEngine.Graphics PUBLIC
    SDL3::SDL3
    glm::glm
)
target_link_libraries(StratiumEngine.Graphics PRIVATE SDL3_image::SDL3_image)

if(BUILD_TESTING)
    add_executable(StratiumEngine.Graphics.Camera.Tests
        tests/PerspectiveCameraTests.cpp
    )
    target_include_directories(StratiumEngine.Graphics.Camera.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(StratiumEngine.Graphics.Camera.Tests PRIVATE glm::glm)
    stratium_copy_mingw_runtime(StratiumEngine.Graphics.Camera.Tests)
    add_test(NAME StratiumEngine.Graphics.Camera.Tests
        COMMAND StratiumEngine.Graphics.Camera.Tests)

    add_executable(StratiumEngine.Graphics.OrthographicCamera.Tests
        tests/OrthographicCameraTests.cpp
    )
    target_include_directories(StratiumEngine.Graphics.OrthographicCamera.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(StratiumEngine.Graphics.OrthographicCamera.Tests PRIVATE glm::glm)
    stratium_copy_mingw_runtime(StratiumEngine.Graphics.OrthographicCamera.Tests)
    add_test(NAME StratiumEngine.Graphics.OrthographicCamera.Tests
        COMMAND StratiumEngine.Graphics.OrthographicCamera.Tests)

    add_executable(StratiumEngine.Graphics.Image.Tests
        tests/ImageDecoderTests.cpp
    )
    target_link_libraries(StratiumEngine.Graphics.Image.Tests PRIVATE
        Stratium::Graphics SDL3_image::SDL3_image)
    add_test(NAME StratiumEngine.Graphics.Image.Tests
        COMMAND StratiumEngine.Graphics.Image.Tests)

    add_executable(StratiumEngine.Graphics.SpriteSheet.Tests
        tests/SpriteSheetTests.cpp
    )
    target_include_directories(StratiumEngine.Graphics.SpriteSheet.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )
    target_link_libraries(
        StratiumEngine.Graphics.SpriteSheet.Tests PRIVATE glm::glm)
    add_test(NAME StratiumEngine.Graphics.SpriteSheet.Tests
        COMMAND StratiumEngine.Graphics.SpriteSheet.Tests)
endif()
