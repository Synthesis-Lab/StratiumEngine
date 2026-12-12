#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace Stratium::Audio {

    struct SoundHandle {
        static constexpr std::uint32_t InvalidIndex = UINT32_MAX;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const { return index != InvalidIndex; }
    };

    struct AudioConfig {
        std::uint32_t sample_rate = 0;
        std::uint32_t channels = 0;
        float master_volume = 1.0f;
        bool no_device = false;
    };

    class AudioEngine {
    public:
        AudioEngine();
        ~AudioEngine();

        AudioEngine(const AudioEngine&) = delete;
        AudioEngine& operator=(const AudioEngine&) = delete;
        AudioEngine(AudioEngine&&) = delete;
        AudioEngine& operator=(AudioEngine&&) = delete;

        bool Initialize(const AudioConfig& config = {});
        void Shutdown();

        SoundHandle LoadSound(const std::string& path, bool streaming = false);
        bool UnloadSound(SoundHandle sound);
        bool Play(SoundHandle sound);
        bool Stop(SoundHandle sound);
        bool SetVolume(SoundHandle sound, float volume);
        bool IsPlaying(SoundHandle sound) const;
        bool SetMasterVolume(float volume);

        bool IsInitialized() const;
        const std::string& GetLastError() const;

    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Audio
