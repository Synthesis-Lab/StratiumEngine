#include "ScriptEngineAudioBindings.hpp"

#include <cmath>
#include <string>
#include <tuple>
#include <utility>

namespace Stratium::Scripting::Detail {

    sol::table CreateAudioModule(
        sol::state& lua, Audio::AudioEngine* audio,
        AudioSoundLoader load_sound, AudioSoundLookup find_sound)
    {
        auto module = lua.create_table();
        module.set_function(
            "play", [audio, load_sound = std::move(load_sound)](
                        const std::string& asset_id) {
                std::string error;
                const auto handle = load_sound(asset_id, error);
                if (!handle) {
                    return std::tuple{false, std::move(error)};
                }
                if (!audio->Play(handle)) {
                    return std::tuple{false, audio->GetLastError()};
                }
                return std::tuple{true, std::string{}};
            });
        module.set_function(
            "stop", [audio, find_sound](const std::string& asset_id) {
                const auto handle = find_sound(asset_id);
                if (!audio || !handle) {
                    return std::tuple{
                        false, std::string{"Sound is not loaded by Lua."}};
                }
                const bool stopped = audio->Stop(handle);
                return std::tuple{
                    stopped,
                    stopped ? std::string{} : audio->GetLastError()};
            });
        module.set_function(
            "is_playing", [audio, find_sound](const std::string& asset_id) {
                const auto handle = find_sound(asset_id);
                return audio && handle && audio->IsPlaying(handle);
            });
        module.set_function(
            "set_volume",
            [audio, find_sound](const std::string& asset_id, float volume) {
                const auto handle = find_sound(asset_id);
                if (!audio || !handle) {
                    return std::tuple{
                        false, std::string{"Sound is not loaded by Lua."}};
                }
                if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f) {
                    return std::tuple{
                        false,
                        std::string{"Sound volume must be between 0 and 1."}};
                }
                const bool changed = audio->SetVolume(handle, volume);
                return std::tuple{
                    changed,
                    changed ? std::string{} : audio->GetLastError()};
            });
        module.set_function(
            "set_master_volume", [audio](float volume) {
                if (!audio) {
                    return std::tuple{
                        false, std::string{"Audio module is unavailable."}};
                }
                if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f) {
                    return std::tuple{
                        false,
                        std::string{"Master volume must be between 0 and 1."}};
                }
                const bool changed = audio->SetMasterVolume(volume);
                return std::tuple{
                    changed,
                    changed ? std::string{} : audio->GetLastError()};
            });
        return module;
    }

} // namespace Stratium::Scripting::Detail