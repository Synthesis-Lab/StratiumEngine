add_library(StratiumEngine.Audio STATIC
    src/AudioEngine.cpp
    include/StratiumEngine/Audio/AudioEngine.hpp
)
add_library(Stratium::Audio ALIAS StratiumEngine.Audio)

target_include_directories(StratiumEngine.Audio
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(StratiumEngine.Audio PUBLIC cxx_std_20)
target_link_libraries(StratiumEngine.Audio
    PRIVATE miniaudio miniaudio_libvorbis
)

if(NOT TARGET miniaudio_libvorbis)
    message(FATAL_ERROR
        "The miniaudio Vorbis decoder is required for OGG asset support.")
endif()

if(WIN32 AND MINGW)
    target_link_libraries(StratiumEngine.Audio PRIVATE ole32 uuid winmm avrt ksuser dsound)
endif()

if(BUILD_TESTING)
    add_executable(StratiumEngine.Audio.Tests
        tests/AudioEngineTests.cpp
    )
    target_compile_definitions(StratiumEngine.Audio.Tests PRIVATE
        STRATIUM_AUDIO_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    )
    target_link_libraries(StratiumEngine.Audio.Tests PRIVATE Stratium::Audio)
    stratium_copy_mingw_runtime(StratiumEngine.Audio.Tests)
    add_test(NAME StratiumEngine.Audio.Tests COMMAND StratiumEngine.Audio.Tests)
endif()
