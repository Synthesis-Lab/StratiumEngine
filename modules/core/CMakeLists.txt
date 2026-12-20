add_library(StratiumEngine.Core STATIC
    src/Engine.cpp
    src/JsonDataSerializer.cpp
    src/Logging/Logger.cpp
    src/SceneSerializer.cpp
    src/World.cpp
    include/StratiumEngine/Core/Config.hpp
    include/StratiumEngine/Core/Core.hpp
    include/StratiumEngine/Core/Engine.hpp
    include/StratiumEngine/Core/EntityName.hpp
    include/StratiumEngine/Core/FixedStepClock.hpp
    include/StratiumEngine/Core/JsonDataSerializer.hpp
    include/StratiumEngine/Core/LuaScriptComponent.hpp
    include/StratiumEngine/Core/RigidBody.hpp
    include/StratiumEngine/Core/RigidBody2D.hpp
    include/StratiumEngine/Core/SceneSerializer.hpp
    include/StratiumEngine/Core/Types.hpp
    include/StratiumEngine/Core/Transform.hpp
    include/StratiumEngine/Core/World.hpp
    include/StratiumEngine/Logging/Logging.hpp
)
add_library(Stratium::Core ALIAS StratiumEngine.Core)

target_include_directories(StratiumEngine.Core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Core PUBLIC cxx_std_20)
target_compile_definitions(StratiumEngine.Core PUBLIC
    ${STRATIUM_PLATFORM_DEFINITION}
    $<$<CONFIG:Debug>:STRATIUM_DEBUG>
)

target_link_libraries(StratiumEngine.Core PUBLIC
    Stratium::Audio
    Stratium::Assets
    Stratium::Graphics
    Stratium::Input
    Stratium::Physics
    Stratium::ECS
    SDL3::SDL3
    glm::glm
)
target_link_libraries(StratiumEngine.Core PUBLIC nlohmann_json::nlohmann_json)

if(BUILD_TESTING)
    add_executable(StratiumEngine.Core.Tests
        tests/WorldTests.cpp
    )
    target_link_libraries(StratiumEngine.Core.Tests PRIVATE Stratium::Core)
    stratium_copy_mingw_runtime(StratiumEngine.Core.Tests)
    add_test(NAME StratiumEngine.Core.Tests COMMAND StratiumEngine.Core.Tests)

    add_executable(StratiumEngine.Core.Engine.Tests
        tests/EngineTests.cpp
    )
    target_link_libraries(StratiumEngine.Core.Engine.Tests PRIVATE Stratium::Core)
    stratium_copy_mingw_runtime(StratiumEngine.Core.Engine.Tests)
    add_test(NAME StratiumEngine.Core.Engine.Tests COMMAND StratiumEngine.Core.Engine.Tests)

    add_executable(StratiumEngine.Core.Timing.Tests
        tests/TimingTests.cpp
    )
    target_link_libraries(StratiumEngine.Core.Timing.Tests PRIVATE Stratium::Core)
    stratium_copy_mingw_runtime(StratiumEngine.Core.Timing.Tests)
    add_test(NAME StratiumEngine.Core.Timing.Tests COMMAND StratiumEngine.Core.Timing.Tests)

    add_executable(StratiumEngine.Core.Scene.Tests
        tests/SceneSerializerTests.cpp
    )
    target_link_libraries(StratiumEngine.Core.Scene.Tests PRIVATE Stratium::Core)
    stratium_copy_mingw_runtime(StratiumEngine.Core.Scene.Tests)
    add_test(NAME StratiumEngine.Core.Scene.Tests
        COMMAND StratiumEngine.Core.Scene.Tests)

    add_executable(StratiumEngine.Core.JsonData.Tests
        tests/JsonDataSerializerTests.cpp
    )
    target_link_libraries(StratiumEngine.Core.JsonData.Tests PRIVATE Stratium::Core)
    stratium_copy_mingw_runtime(StratiumEngine.Core.JsonData.Tests)
    add_test(NAME StratiumEngine.Core.JsonData.Tests
        COMMAND StratiumEngine.Core.JsonData.Tests)
endif()
