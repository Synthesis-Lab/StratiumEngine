add_library(StratiumEngine.Physics STATIC
    src/PhysicsWorld.cpp
    include/StratiumEngine/Physics/PhysicsWorld.hpp
)
add_library(Stratium::Physics ALIAS StratiumEngine.Physics)

target_include_directories(StratiumEngine.Physics PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Physics PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Physics
    PUBLIC glm::glm
    PRIVATE Jolt
)
