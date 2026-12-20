add_library(StratiumEngine.Assets STATIC
    src/AnimationSampler.cpp
    src/AssetManager.cpp
    src/CgltfImplementation.cpp
    src/GltfImporter.cpp
    src/GltfModelParser.cpp
    src/ObjImporter.cpp
    include/StratiumEngine/Assets/AssetManager.hpp
    include/StratiumEngine/Assets/AnimationSampler.hpp
    include/StratiumEngine/Assets/GltfImporter.hpp
    include/StratiumEngine/Assets/ModelAsset.hpp
    include/StratiumEngine/Assets/ObjImporter.hpp
)
add_library(Stratium::Assets ALIAS StratiumEngine.Assets)

target_include_directories(StratiumEngine.Assets PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Assets PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Assets PUBLIC glm::glm)
target_include_directories(StratiumEngine.Assets PRIVATE "${cgltf_SOURCE_DIR}")

if(BUILD_TESTING)
    add_executable(StratiumEngine.Assets.Tests
        tests/AssetManagerTests.cpp
    )
    target_link_libraries(StratiumEngine.Assets.Tests PRIVATE Stratium::Assets)
    stratium_copy_mingw_runtime(StratiumEngine.Assets.Tests)
    add_test(NAME StratiumEngine.Assets.Tests COMMAND StratiumEngine.Assets.Tests)

    add_executable(StratiumEngine.Assets.ObjImporter.Tests
        tests/ObjImporterTests.cpp
    )
    target_link_libraries(
        StratiumEngine.Assets.ObjImporter.Tests PRIVATE Stratium::Assets)
    stratium_copy_mingw_runtime(StratiumEngine.Assets.ObjImporter.Tests)
    add_test(
        NAME StratiumEngine.Assets.ObjImporter.Tests
        COMMAND StratiumEngine.Assets.ObjImporter.Tests)

    add_executable(StratiumEngine.Assets.GltfImporter.Tests
        tests/GltfImporterTests.cpp
    )
    target_link_libraries(
        StratiumEngine.Assets.GltfImporter.Tests PRIVATE Stratium::Assets)
    stratium_copy_mingw_runtime(StratiumEngine.Assets.GltfImporter.Tests)
    add_test(
        NAME StratiumEngine.Assets.GltfImporter.Tests
        COMMAND StratiumEngine.Assets.GltfImporter.Tests)

    add_executable(StratiumEngine.Assets.Animation.Tests
        tests/AnimationSamplerTests.cpp
    )
    target_link_libraries(
        StratiumEngine.Assets.Animation.Tests PRIVATE Stratium::Assets)
    stratium_copy_mingw_runtime(StratiumEngine.Assets.Animation.Tests)
    add_test(
        NAME StratiumEngine.Assets.Animation.Tests
        COMMAND StratiumEngine.Assets.Animation.Tests)
endif()
