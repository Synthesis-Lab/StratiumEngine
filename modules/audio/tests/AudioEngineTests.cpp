#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "AudioTestFixtures.hpp"

#include <cmath>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <thread>

namespace {

    void Check(bool condition, const std::string& message)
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

    void WriteLittleEndian16(std::ofstream& file, std::uint16_t value)
    {
        file.put(static_cast<char>(value & 0xFF));
        file.put(static_cast<char>((value >> 8) & 0xFF));
    }

    void WriteLittleEndian32(std::ofstream& file, std::uint32_t value)
    {
        for (unsigned int shift = 0; shift < 32; shift += 8) {
            file.put(static_cast<char>((value >> shift) & 0xFF));
        }
    }

    void WriteSilentWave(const std::filesystem::path& path)
    {
        constexpr std::uint32_t SampleBytes = 32;
        std::ofstream file{path, std::ios::binary};
        file.write("RIFF", 4);
        WriteLittleEndian32(file, 36 + SampleBytes);
        file.write("WAVEfmt ", 8);
        WriteLittleEndian32(file, 16);
        WriteLittleEndian16(file, 1);
        WriteLittleEndian16(file, 1);
        WriteLittleEndian32(file, 8000);
        WriteLittleEndian32(file, 16000);
        WriteLittleEndian16(file, 2);
        WriteLittleEndian16(file, 16);
        file.write("data", 4);
        WriteLittleEndian32(file, SampleBytes);
        for (std::uint32_t i = 0; i < SampleBytes; ++i) {
            file.put('\0');
        }
        Check(static_cast<bool>(file), "WAV fixture should be writable");
    }

    void WriteToneWave(const std::filesystem::path& path)
    {
        constexpr std::uint32_t SampleRate = 48000;
        constexpr std::uint16_t Channels = 2;
        constexpr std::uint32_t DurationFrames = SampleRate * 2;
        constexpr std::uint32_t BytesPerFrame = Channels * sizeof(std::int16_t);
        constexpr std::uint32_t SampleBytes = DurationFrames * BytesPerFrame;
        constexpr double ToneFrequency = 440.0;
        constexpr double Amplitude = 0.2;
        constexpr double Pi = 3.14159265358979323846;

        std::ofstream file{path, std::ios::binary};
        file.write("RIFF", 4);
        WriteLittleEndian32(file, 36 + SampleBytes);
        file.write("WAVEfmt ", 8);
        WriteLittleEndian32(file, 16);
        WriteLittleEndian16(file, 1);
        WriteLittleEndian16(file, Channels);
        WriteLittleEndian32(file, SampleRate);
        WriteLittleEndian32(file, SampleRate * BytesPerFrame);
        WriteLittleEndian16(file, static_cast<std::uint16_t>(BytesPerFrame));
        WriteLittleEndian16(file, 16);
        file.write("data", 4);
        WriteLittleEndian32(file, SampleBytes);

        for (std::uint32_t frame = 0; frame < DurationFrames; ++frame) {
            const auto phase = 2.0 * Pi * ToneFrequency * frame / SampleRate;
            const auto sample = static_cast<std::int16_t>(
                std::sin(phase) * Amplitude *
                std::numeric_limits<std::int16_t>::max());
            const auto encoded_sample = static_cast<std::uint16_t>(sample);
            for (std::uint16_t channel = 0; channel < Channels; ++channel) {
                WriteLittleEndian16(file, encoded_sample);
            }
        }
        Check(static_cast<bool>(file), "tone WAV should be writable");
    }

    void TestPhysicalDevicePlayback()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("stratium-audio-device-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        std::filesystem::create_directories(temporary_directory);
        const auto wav_path = temporary_directory / "device-tone.wav";
        WriteToneWave(wav_path);

        Stratium::Audio::AudioEngine audio;
        Check(audio.Initialize(),
            "physical audio device should initialize: " + audio.GetLastError());
        const auto sound = audio.LoadSound(wav_path.string());
        Check(static_cast<bool>(sound),
            "device-test tone should load: " + audio.GetLastError());
        Check(audio.SetVolume(sound, 0.4f),
            "device-test tone volume should be configurable");
        Check(audio.Play(sound),
            "device-test tone should play: " + audio.GetLastError());
        std::this_thread::sleep_for(std::chrono::milliseconds{800});
        Check(audio.IsPlaying(sound),
            "device-test tone should remain active during playback");
        Check(audio.Stop(sound), "device-test tone should stop");
        Check(!audio.IsPlaying(sound), "device-test tone should report stopped");

        audio.Shutdown();
        std::filesystem::remove_all(temporary_directory);
        std::cout << "Physical audio device playback passed.\n";
    }

    void TestWaveAndVorbisPlayback()
    {
        const auto temporary_directory =
            std::filesystem::temp_directory_path() /
            ("stratium-audio-" +
             std::to_string(std::chrono::steady_clock::now()
                                .time_since_epoch()
                                .count()));
        std::filesystem::create_directories(temporary_directory);
        const auto wav_path = temporary_directory / "tone.wav";
        const auto ogg_path = temporary_directory / "tone.ogg";
        const auto malformed_path = temporary_directory / "malformed.ogg";
        WriteSilentWave(wav_path);
        Stratium::Audio::TestFixtures::WriteToneOgg(ogg_path);
        {
            std::ofstream file{malformed_path, std::ios::binary};
            file << "not an ogg stream";
        }

        Stratium::Audio::AudioEngine audio;
        Stratium::Audio::AudioConfig config;
        config.sample_rate = 48000;
        config.channels = 2;
        config.no_device = true;
        const bool initialized = audio.Initialize(config);
        Check(initialized,
            "audio should initialize without a physical device: " +
                audio.GetLastError());
        const auto wav = audio.LoadSound(wav_path.string());
        Check(static_cast<bool>(wav),
            "valid WAV assets should load: " + audio.GetLastError());
        const auto ogg = audio.LoadSound(ogg_path.string());
        Check(static_cast<bool>(ogg),
            "valid OGG Vorbis assets should load: " + audio.GetLastError());
        Check(audio.SetVolume(ogg, 0.25f),
            "audio preview volume should be configurable");
        Check(audio.Play(ogg), "Vorbis playback should start");
        Check(audio.IsPlaying(ogg), "playing state should be observable");
        Check(audio.Stop(ogg), "Vorbis playback should stop");
        Check(!audio.IsPlaying(ogg), "stopped audio should report inactive");
        Check(audio.UnloadSound(wav) && audio.UnloadSound(ogg),
            "loaded audio handles should release cleanly");
        Check(!audio.LoadSound(malformed_path.string()),
            "malformed OGG files should fail explicitly");
        Check(!audio.GetLastError().empty(),
            "malformed OGG files should provide a decoder diagnostic");

        audio.Shutdown();
        std::filesystem::remove_all(temporary_directory);
    }

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string{argv[1]} == "--device-playback") {
        TestPhysicalDevicePlayback();
        return EXIT_SUCCESS;
    }
    Check(argc == 1, "usage: StratiumEngine.Audio.Tests [--device-playback]");
    TestUninitializedOperationsFailClearly();
    TestInvalidConfigurationAndShutdown();
    TestWaveAndVorbisPlayback();
    std::cout << "Audio engine validation tests passed.\n";
    return EXIT_SUCCESS;
}
