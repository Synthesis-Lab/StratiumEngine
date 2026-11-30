add_library(StratiumEngine.Core STATIC
    src/Engine.cpp
    src/Logging/Logger.cpp
    include/StratiumEngine/Core/Config.hpp
    include/StratiumEngine/Core/Core.hpp
    include/StratiumEngine/Core/Engine.hpp
    include/StratiumEngine/Core/Types.hpp
    include/StratiumEngine/Logging/Logging.hpp
)

target_include_directories(StratiumEngine.Core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Core PUBLIC cxx_std_20)
target_compile_definitions(StratiumEngine.Core PUBLIC
    ${STRATIUM_PLATFORM_DEFINITION}
    $<$<CONFIG:Debug>:STRATIUM_DEBUG>
)

target_link_libraries(StratiumEngine.Core PUBLIC
    StratiumEngine.Audio
    StratiumEngine.Graphics
    StratiumEngine.Input
    StratiumEngine.Physics
    SDL3::SDL3
    glm::glm
)
