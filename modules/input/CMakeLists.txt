add_library(StratiumEngine.Input STATIC
    src/InputManager.cpp
    include/StratiumEngine/Input/InputManager.hpp
)
add_library(Stratium::Input ALIAS StratiumEngine.Input)

target_include_directories(StratiumEngine.Input PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Input PUBLIC cxx_std_20)
target_compile_definitions(StratiumEngine.Input PUBLIC
    ${STRATIUM_PLATFORM_DEFINITION}
    $<$<CONFIG:Debug>:STRATIUM_DEBUG>
)

target_link_libraries(StratiumEngine.Input PUBLIC
    SDL3::SDL3
)
