add_library(StratiumEngine.Editor.UI STATIC
    src/Editor.cpp
    include/StratiumEngine/Editor/Editor.hpp
)
add_library(Stratium::Editor ALIAS StratiumEngine.Editor.UI)

target_include_directories(StratiumEngine.Editor.UI PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Editor.UI PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Editor.UI
    PUBLIC Stratium::Core Stratium::Scripting
    PRIVATE StratiumDearImGui
)

add_executable(StratiumEngine.Editor
    app/EditorApp.cpp
)
target_link_libraries(StratiumEngine.Editor PRIVATE
    Stratium::Editor
    StratiumDearImGui
)
stratium_copy_mingw_runtime(StratiumEngine.Editor)
add_custom_command(TARGET StratiumEngine.Editor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/assets/StratiumEditorIcon.bmp"
        "$<TARGET_FILE_DIR:StratiumEngine.Editor>"
    VERBATIM
)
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
