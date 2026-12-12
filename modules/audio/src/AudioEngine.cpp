#include "StratiumEngine/Audio/AudioEngine.hpp"

#include <miniaudio.h>
#include <miniaudio_libvorbis.h>

#include <cmath>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

namespace Stratium::Audio {

    class AudioEngine::Impl {
    public:
        struct SoundSlot {
            std::unique_ptr<ma_sound> sound;
            std::uint32_t generation = 1;
        };

        bool Initialize(const AudioConfig& config)
        {
            if (engine_initialized) {
                error = "Audio engine is already initialized.";
                return false;
            }
            if (!std::isfinite(config.master_volume) || config.master_volume < 0.0f) {
                error = "Master volume must be finite and non-negative.";
                return false;
            }

            auto engine_config = ma_engine_config_init();
            if (config.sample_rate != 0) {
                engine_config.sampleRate = config.sample_rate;
            }
            if (config.channels != 0) {
                engine_config.channels = config.channels;
            }
            engine_config.noDevice = config.no_device ? MA_TRUE : MA_FALSE;

            ma_decoding_backend_vtable* decoding_backends[]{
                ma_decoding_backend_libvorbis};
            auto resource_manager_config = ma_resource_manager_config_init();
            resource_manager_config.ppCustomDecodingBackendVTables =
                decoding_backends;
            resource_manager_config.customDecodingBackendCount =
                static_cast<ma_uint32>(std::size(decoding_backends));
            const auto resource_manager_result =
                ma_resource_manager_init(
                    &resource_manager_config, &resource_manager);
            if (resource_manager_result != MA_SUCCESS) {
                error = std::string("Failed to initialize audio resources: ") +
                        ma_result_description(resource_manager_result);
                return false;
            }
            resource_manager_initialized = true;
            engine_config.pResourceManager = &resource_manager;

            const auto result = ma_engine_init(&engine_config, &engine);
            if (result != MA_SUCCESS) {
                error = std::string("Failed to initialize miniaudio: ") + ma_result_description(result);
                ma_resource_manager_uninit(&resource_manager);
                resource_manager_initialized = false;
                return false;
            }

            engine_initialized = true;
            ma_engine_set_volume(&engine, config.master_volume);
            error.clear();
            return true;
        }

        void Shutdown()
        {
            if (!engine_initialized && !resource_manager_initialized) {
                return;
            }
            if (engine_initialized) {
                for (auto& slot : sounds) {
                    if (slot.sound) {
                        ma_sound_stop(slot.sound.get());
                        ma_sound_uninit(slot.sound.get());
                        slot.sound.reset();
                        ++slot.generation;
                        if (slot.generation == 0) {
                            ++slot.generation;
                        }
                    }
                }
                ma_engine_uninit(&engine);
                engine_initialized = false;
            }
            if (resource_manager_initialized) {
                ma_resource_manager_uninit(&resource_manager);
                resource_manager_initialized = false;
            }
            free_slots.clear();
            for (std::uint32_t index = 0; index < sounds.size(); ++index) {
                auto& slot = sounds[index];
                slot.sound.reset();
                ++slot.generation;
                if (slot.generation == 0) {
                    ++slot.generation;
                }
                free_slots.push_back(index);
            }
            error.clear();
        }

        SoundHandle LoadSound(const std::string& path, bool streaming)
        {
            if (!engine_initialized) {
                error = "Audio engine is not initialized.";
                return {};
            }
            if (path.empty()) {
                error = "Sound path must not be empty.";
                return {};
            }

            auto sound = std::make_unique<ma_sound>();
            const auto flags = streaming ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE;
            const auto result = ma_sound_init_from_file(&engine, path.c_str(), flags, nullptr, nullptr, sound.get());
            if (result != MA_SUCCESS) {
                error = std::string("Failed to load sound '") + path + "': " + ma_result_description(result);
                return {};
            }

            std::uint32_t index;
            if (free_slots.empty()) {
                index = static_cast<std::uint32_t>(sounds.size());
                sounds.emplace_back();
            } else {
                index = free_slots.back();
                free_slots.pop_back();
            }

            auto& slot = sounds[index];
            slot.sound = std::move(sound);
            error.clear();
            return {index, slot.generation};
        }

        bool UnloadSound(SoundHandle handle)
        {
            auto* slot = GetSlot(handle);
            if (!slot) {
                error = "Invalid or expired sound handle.";
                return false;
            }
            ma_sound_stop(slot->sound.get());
            ma_sound_uninit(slot->sound.get());
            slot->sound.reset();
            ++slot->generation;
            if (slot->generation == 0) {
                ++slot->generation;
            }
            free_slots.push_back(handle.index);
            error.clear();
            return true;
        }

        bool Play(SoundHandle handle)
        {
            auto* slot = GetSlot(handle);
            if (!slot) {
                error = "Invalid or expired sound handle.";
                return false;
            }
            if (ma_sound_is_playing(slot->sound.get()) != MA_TRUE) {
                const auto seek_result = ma_sound_seek_to_pcm_frame(slot->sound.get(), 0);
                if (seek_result != MA_SUCCESS) {
                    return SetResult(seek_result, "Failed to rewind sound.");
                }
            }
            const auto result = ma_sound_start(slot->sound.get());
            return SetResult(result, "Failed to start sound.");
        }

        bool Stop(SoundHandle handle)
        {
            auto* slot = GetSlot(handle);
            if (!slot) {
                error = "Invalid or expired sound handle.";
                return false;
            }
            return SetResult(ma_sound_stop(slot->sound.get()), "Failed to stop sound.");
        }

        bool SetVolume(SoundHandle handle, float volume)
        {
            auto* slot = GetSlot(handle);
            if (!slot || !std::isfinite(volume) || volume < 0.0f) {
                error = "Invalid sound handle or volume.";
                return false;
            }
            ma_sound_set_volume(slot->sound.get(), volume);
            error.clear();
            return true;
        }

        bool IsPlaying(SoundHandle handle) const
        {
            const auto* slot = GetSlot(handle);
            return slot && ma_sound_is_playing(slot->sound.get()) == MA_TRUE;
        }

        bool SetMasterVolume(float volume)
        {
            if (!engine_initialized || !std::isfinite(volume) || volume < 0.0f) {
                error = "Audio engine is not initialized or master volume is invalid.";
                return false;
            }
            ma_engine_set_volume(&engine, volume);
            error.clear();
            return true;
        }

        bool IsValid(SoundHandle handle) const
        {
            return GetSlot(handle) != nullptr;
        }

        SoundSlot* GetSlot(SoundHandle handle)
        {
            if (!engine_initialized || handle.index >= sounds.size()) {
                return nullptr;
            }
            auto& slot = sounds[handle.index];
            return slot.sound && slot.generation == handle.generation ? &slot : nullptr;
        }

        const SoundSlot* GetSlot(SoundHandle handle) const
        {
            if (!engine_initialized || handle.index >= sounds.size()) {
                return nullptr;
            }
            const auto& slot = sounds[handle.index];
            return slot.sound && slot.generation == handle.generation ? &slot : nullptr;
        }

        bool SetResult(ma_result result, const char* message)
        {
            if (result != MA_SUCCESS) {
                error = std::string(message) + " " + ma_result_description(result);
                return false;
            }
            error.clear();
            return true;
        }

        ma_engine engine{};
        ma_resource_manager resource_manager{};
        bool engine_initialized = false;
        bool resource_manager_initialized = false;
        std::vector<SoundSlot> sounds;
        std::vector<std::uint32_t> free_slots;
        std::string error;
    };

    AudioEngine::AudioEngine() : m_impl(std::make_unique<Impl>()) {}
    AudioEngine::~AudioEngine() { Shutdown(); }

    bool AudioEngine::Initialize(const AudioConfig& config) { return m_impl->Initialize(config); }
    void AudioEngine::Shutdown() { m_impl->Shutdown(); }
    SoundHandle AudioEngine::LoadSound(const std::string& path, bool streaming)
    {
        return m_impl->LoadSound(path, streaming);
    }
    bool AudioEngine::UnloadSound(SoundHandle sound) { return m_impl->UnloadSound(sound); }
    bool AudioEngine::Play(SoundHandle sound) { return m_impl->Play(sound); }
    bool AudioEngine::Stop(SoundHandle sound) { return m_impl->Stop(sound); }
    bool AudioEngine::SetVolume(SoundHandle sound, float volume) { return m_impl->SetVolume(sound, volume); }
    bool AudioEngine::IsPlaying(SoundHandle sound) const { return m_impl->IsPlaying(sound); }
    bool AudioEngine::SetMasterVolume(float volume) { return m_impl->SetMasterVolume(volume); }
    bool AudioEngine::IsInitialized() const { return m_impl && m_impl->engine_initialized; }
    const std::string& AudioEngine::GetLastError() const { return m_impl->error; }

} // namespace Stratium::Audio
