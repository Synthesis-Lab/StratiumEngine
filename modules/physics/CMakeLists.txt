add_library(StratiumEngine.Physics STATIC
    src/Physics2DWorld.cpp
    src/PhysicsWorld.cpp
    include/StratiumEngine/Physics/Physics2DWorld.hpp
    include/StratiumEngine/Physics/PhysicsWorld.hpp
)
add_library(Stratium::Physics ALIAS StratiumEngine.Physics)

target_include_directories(StratiumEngine.Physics PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Physics PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Physics
    PUBLIC glm::glm
    PRIVATE Jolt box2d
)

if(BUILD_TESTING)
    add_executable(StratiumEngine.Physics.Tests
        tests/PhysicsWorldTests.cpp
    )
    target_link_libraries(StratiumEngine.Physics.Tests PRIVATE Stratium::Physics)
    stratium_copy_mingw_runtime(StratiumEngine.Physics.Tests)
    add_test(NAME StratiumEngine.Physics.Tests COMMAND StratiumEngine.Physics.Tests)

    add_executable(StratiumEngine.Physics2D.Tests
        tests/Physics2DWorldTests.cpp
    )
    target_link_libraries(StratiumEngine.Physics2D.Tests PRIVATE Stratium::Physics)
    stratium_copy_mingw_runtime(StratiumEngine.Physics2D.Tests)
    add_test(NAME StratiumEngine.Physics2D.Tests COMMAND StratiumEngine.Physics2D.Tests)
endif()
