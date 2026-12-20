add_library(StratiumEngine.Editor.UI STATIC
    src/Editor.cpp
    src/EditorAssetCatalog.cpp
    src/EditorConfig.cpp
    src/EditorFontValidation.cpp
    src/SpriteSheetMetadata.cpp
    src/LuaTemplateMigration.cpp
    src/EditorTheme.cpp
    src/GltfAssetParser.cpp
    src/EditorHistory.cpp
    src/ProjectLibrary.cpp
    src/GltfImport.cpp
    src/ObjAssetParser.cpp
    src/ObjImport.cpp
    include/StratiumEngine/Editor/Editor.hpp
)
add_library(Stratium::Editor ALIAS StratiumEngine.Editor.UI)

target_include_directories(StratiumEngine.Editor.UI PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_include_directories(StratiumEngine.Editor.UI PRIVATE
    "${cgltf_SOURCE_DIR}"
)

target_compile_features(StratiumEngine.Editor.UI PUBLIC cxx_std_20)
target_compile_definitions(StratiumEngine.Editor.UI PRIVATE
    STRATIUM_PROJECT_ROOT="${PROJECT_SOURCE_DIR}"
)
target_link_libraries(StratiumEngine.Editor.UI
    PUBLIC Stratium::Core Stratium::Scripting Stratium::FileSystem
    PRIVATE StratiumDearImGui nlohmann_json::nlohmann_json
            tomlplusplus::tomlplusplus
)
set(STRATIUM_EDITOR_ICON_ICO_PATH
    "${PROJECT_SOURCE_DIR}/resources/StratiumIcon.ico"
)
set(STRATIUM_EDITOR_ICON_PNG_PATH
    "${PROJECT_SOURCE_DIR}/resources/StratiumIcon.png"
)
file(TO_CMAKE_PATH
    "${STRATIUM_EDITOR_ICON_ICO_PATH}"
    STRATIUM_EDITOR_ICON_RC_PATH
)
configure_file(
    app/StratiumEditor.rc.in
    "${CMAKE_CURRENT_BINARY_DIR}/StratiumEditor.rc"
    @ONLY
)
set_source_files_properties(
    "${CMAKE_CURRENT_BINARY_DIR}/StratiumEditor.rc"
    PROPERTIES OBJECT_DEPENDS "${STRATIUM_EDITOR_ICON_ICO_PATH}"
)

add_executable(StratiumEngine.Editor
    app/EditorApp.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/StratiumEditor.rc"
)
target_include_directories(StratiumEngine.Editor PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
set_property(TARGET StratiumEngine.Editor APPEND PROPERTY LINK_DEPENDS
    "${STRATIUM_EDITOR_ICON_PNG_PATH}"
)
target_link_libraries(StratiumEngine.Editor PRIVATE
    Stratium::Editor
    StratiumDearImGui
)
stratium_copy_mingw_runtime(StratiumEngine.Editor)
add_custom_command(TARGET StratiumEngine.Editor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${STRATIUM_EDITOR_ICON_PNG_PATH}"
        "$<TARGET_FILE_DIR:StratiumEngine.Editor>"
    VERBATIM
)
add_custom_command(TARGET StratiumEngine.Editor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/resources/StratiumReadme.png"
        "$<TARGET_FILE_DIR:StratiumEngine.Editor>"
    VERBATIM
)
foreach(editor_font IN ITEMS
        Inter-Regular.ttf
        JetBrainsMono-Regular.ttf
        Lucide.ttf)
    add_custom_command(TARGET StratiumEngine.Editor POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/resources/fonts/${editor_font}"
            "$<TARGET_FILE_DIR:StratiumEngine.Editor>/${editor_font}"
        VERBATIM
    )
endforeach()
if(TARGET StratiumEngine.LuaJIT)
    get_target_property(_stratium_lua_runtime_dll
        StratiumEngine.LuaJIT IMPORTED_LOCATION)
    add_custom_command(TARGET StratiumEngine.Editor POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${_stratium_lua_runtime_dll}"
            "$<TARGET_FILE_DIR:StratiumEngine.Editor>"
        VERBATIM
    )
endif()

if(BUILD_TESTING)
    add_executable(StratiumEngine.Editor.Tests
        tests/GltfAssetParserTests.cpp
    )
    target_include_directories(StratiumEngine.Editor.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_link_libraries(StratiumEngine.Editor.Tests PRIVATE Stratium::Editor)
    add_test(
        NAME StratiumEngine.Editor.Tests
        COMMAND StratiumEngine.Editor.Tests
    )

    add_executable(StratiumEngine.Editor.Gltf.GPU.Tests
        tests/GltfGpuImportTests.cpp
    )
    target_include_directories(StratiumEngine.Editor.Gltf.GPU.Tests PRIVATE
        "${PROJECT_SOURCE_DIR}/modules/graphics/tests"
    )
    target_link_libraries(
        StratiumEngine.Editor.Gltf.GPU.Tests PRIVATE
        Stratium::Editor SDL3_image::SDL3_image vorbisenc)
    stratium_copy_mingw_runtime(StratiumEngine.Editor.Gltf.GPU.Tests)

    add_executable(StratiumEngine.Editor.History.Tests
        tests/EditorHistoryTests.cpp
        src/EditorHistory.cpp
    )
    target_include_directories(StratiumEngine.Editor.History.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.History.Tests PRIVATE cxx_std_20)
    add_test(
        NAME StratiumEngine.Editor.History.Tests
        COMMAND StratiumEngine.Editor.History.Tests
    )

    add_executable(StratiumEngine.Editor.Viewport.Tests
        tests/ViewportMathTests.cpp
    )
    target_include_directories(StratiumEngine.Editor.Viewport.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Viewport.Tests PRIVATE cxx_std_20)
    target_link_libraries(StratiumEngine.Editor.Viewport.Tests PRIVATE glm::glm)
    add_test(
        NAME StratiumEngine.Editor.Viewport.Tests
        COMMAND StratiumEngine.Editor.Viewport.Tests
    )

    add_executable(StratiumEngine.Editor.Palette.Tests
        tests/EditorPaletteTests.cpp
    )
    target_include_directories(StratiumEngine.Editor.Palette.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Palette.Tests PRIVATE cxx_std_20)
    add_test(
        NAME StratiumEngine.Editor.Palette.Tests
        COMMAND StratiumEngine.Editor.Palette.Tests
    )

    add_executable(StratiumEngine.Editor.Theme.Tests
        tests/EditorThemeTests.cpp
        src/EditorTheme.cpp
    )
    target_include_directories(StratiumEngine.Editor.Theme.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Theme.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.Theme.Tests PRIVATE StratiumDearImGui)
    add_test(
        NAME StratiumEngine.Editor.Theme.Tests
        COMMAND StratiumEngine.Editor.Theme.Tests
    )

    add_executable(StratiumEngine.Editor.AssetCatalog.Tests
        tests/EditorAssetCatalogTests.cpp
        src/EditorAssetCatalog.cpp
    )
    target_include_directories(StratiumEngine.Editor.AssetCatalog.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.AssetCatalog.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.AssetCatalog.Tests PRIVATE nlohmann_json::nlohmann_json)
    add_test(
        NAME StratiumEngine.Editor.AssetCatalog.Tests
        COMMAND StratiumEngine.Editor.AssetCatalog.Tests
    )

    add_executable(StratiumEngine.Editor.Config.Tests
        tests/EditorConfigTests.cpp
        src/EditorConfig.cpp
    )
    target_include_directories(StratiumEngine.Editor.Config.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Config.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.Config.Tests PRIVATE tomlplusplus::tomlplusplus)
    add_test(
        NAME StratiumEngine.Editor.Config.Tests
        COMMAND StratiumEngine.Editor.Config.Tests
    )

    add_executable(StratiumEngine.Editor.ProjectLibrary.Tests
        tests/ProjectLibraryTests.cpp
        src/ProjectLibrary.cpp
        src/EditorConfig.cpp
    )
    target_include_directories(StratiumEngine.Editor.ProjectLibrary.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.ProjectLibrary.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.ProjectLibrary.Tests PRIVATE
        Stratium::Core nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)
    add_test(
        NAME StratiumEngine.Editor.ProjectLibrary.Tests
        COMMAND StratiumEngine.Editor.ProjectLibrary.Tests
    )

    add_executable(StratiumEngine.Editor.Startup.Tests
        tests/EditorStartupTests.cpp
    )
    target_include_directories(StratiumEngine.Editor.Startup.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Startup.Tests PRIVATE cxx_std_20)
    add_test(
        NAME StratiumEngine.Editor.Startup.Tests
        COMMAND StratiumEngine.Editor.Startup.Tests
    )

    add_executable(StratiumEngine.Editor.Font.Tests
        tests/EditorFontValidationTests.cpp
        src/EditorFontValidation.cpp
    )
    target_include_directories(StratiumEngine.Editor.Font.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Font.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.Font.Tests PRIVATE StratiumDearImGui)
    add_test(
        NAME StratiumEngine.Editor.Font.Tests
        COMMAND StratiumEngine.Editor.Font.Tests
    )

    add_executable(StratiumEngine.Editor.Obj.Tests
        tests/ObjAssetParserTests.cpp
        src/ObjAssetParser.cpp
    )
    target_include_directories(StratiumEngine.Editor.Obj.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_compile_features(StratiumEngine.Editor.Obj.Tests PRIVATE cxx_std_20)
    target_link_libraries(
        StratiumEngine.Editor.Obj.Tests PRIVATE Stratium::Graphics)
    add_test(
        NAME StratiumEngine.Editor.Obj.Tests
        COMMAND StratiumEngine.Editor.Obj.Tests
    )

    add_executable(StratiumEngine.Editor.SpriteSheet.Tests
        tests/SpriteSheetMetadataTests.cpp
        src/SpriteSheetMetadata.cpp
    )
    target_include_directories(StratiumEngine.Editor.SpriteSheet.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_link_libraries(
        StratiumEngine.Editor.SpriteSheet.Tests PRIVATE
        Stratium::Graphics nlohmann_json::nlohmann_json)
    add_test(
        NAME StratiumEngine.Editor.SpriteSheet.Tests
        COMMAND StratiumEngine.Editor.SpriteSheet.Tests
    )

    add_executable(StratiumEngine.Editor.LuaTemplateMigration.Tests
        tests/LuaTemplateMigrationTests.cpp
        src/LuaTemplateMigration.cpp
    )
    target_include_directories(
        StratiumEngine.Editor.LuaTemplateMigration.Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    add_test(
        NAME StratiumEngine.Editor.LuaTemplateMigration.Tests
        COMMAND StratiumEngine.Editor.LuaTemplateMigration.Tests
    )
endif()
