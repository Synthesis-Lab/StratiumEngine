#include "StratiumEngine/Audio/AudioEngine.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestUninitializedOperationsFailClearly()
    {
        Stratium::Audio::AudioEngine audio;
        Check(!audio.IsInitialized(), "audio should start uninitialized");
        Check(!audio.LoadSound("missing.wav"),
            "loading a sound before initialization should fail");
        Check(!audio.GetLastError().empty(),
            "loading before initialization should report an error");
        Check(!audio.SetMasterVolume(0.5f),
            "master volume cannot be set before initialization");
        Check(!audio.Play({0, 1}), "an uninitialized engine cannot play a sound");
        Check(!audio.Stop({0, 1}), "an uninitialized engine cannot stop a sound");
        Check(!audio.UnloadSound({0, 1}), "an uninitialized engine cannot unload a sound");
        Check(!audio.SetVolume({0, 1}, 0.5f),
            "an uninitialized engine cannot set sound volume");
        Check(!audio.IsPlaying({0, 1}), "an uninitialized sound is not playing");
    }

    void TestInvalidConfigurationAndShutdown()
    {
        Stratium::Audio::AudioEngine audio;
        Stratium::Audio::AudioConfig config;
        config.master_volume = std::numeric_limits<float>::quiet_NaN();
        Check(!audio.Initialize(config),
            "non-finite master volume should be rejected before device initialization");
        Check(!audio.IsInitialized(), "invalid configuration must not initialize audio");
        Check(!audio.GetLastError().empty(),
            "invalid configuration should report an error");

        config.master_volume = -0.1f;
        Check(!audio.Initialize(config), "negative master volume should be rejected");
        Check(!audio.IsInitialized(), "negative volume must not initialize audio");

        audio.Shutdown();
        audio.Shutdown();
        Check(!audio.IsInitialized(), "shutdown should be safe when never initialized");
    }

} // namespace

int main()
{
    TestUninitializedOperationsFailClearly();
    TestInvalidConfigurationAndShutdown();
    std::cout << "Audio engine validation tests passed.\n";
    return EXIT_SUCCESS;
}
