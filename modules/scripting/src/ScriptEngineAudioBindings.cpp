#include "ScriptEngineAudioBindings.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace Stratium::Scripting::Detail {

    void PushAudioModule(
        lua_State* lua, Audio::AudioEngine* audio,
        AudioSoundLoader load_sound, AudioSoundLookup find_sound)
    {
        lua_newtable(lua);
        const int module_index = lua_gettop(lua);

        SetTableFunction(
            lua, module_index, "play",
            [audio, load_sound = std::move(load_sound)](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                std::string error;
                const auto handle = load_sound(asset_id, error);
                if (!handle) {
                    return PushBoolErrorTuple(state, false, error);
                }
                if (!audio->Play(handle)) {
                    return PushBoolErrorTuple(
                        state, false, audio->GetLastError());
                }
                return PushBoolErrorTuple(state, true, {});
            });
        SetTableFunction(
            lua, module_index, "stop",
            [audio, find_sound](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                const auto handle = find_sound(asset_id);
                if (!audio || !handle) {
                    return PushBoolErrorTuple(
                        state, false, "Sound is not loaded by Lua.");
                }
                const bool stopped = audio->Stop(handle);
                return PushBoolErrorTuple(
                    state, stopped,
                    stopped ? std::string{} : audio->GetLastError());
            });
        SetTableFunction(
            lua, module_index, "is_playing",
            [audio, find_sound](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                const auto handle = find_sound(asset_id);
                lua_pushboolean(
                    state, (audio && handle && audio->IsPlaying(handle)) ? 1 : 0);
                return 1;
            });
        SetTableFunction(
            lua, module_index, "set_volume",
            [audio, find_sound](lua_State* state) {
                const std::string asset_id = CheckString(state, 1);
                const float volume = CheckFloat(state, 2);
                const auto handle = find_sound(asset_id);
                if (!audio || !handle) {
                    return PushBoolErrorTuple(
                        state, false, "Sound is not loaded by Lua.");
                }
                if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f) {
                    return PushBoolErrorTuple(
                        state, false, "Sound volume must be between 0 and 1.");
                }
                const bool changed = audio->SetVolume(handle, volume);
                return PushBoolErrorTuple(
                    state, changed,
                    changed ? std::string{} : audio->GetLastError());
            });
        SetTableFunction(
            lua, module_index, "set_master_volume",
            [audio](lua_State* state) {
                const float volume = CheckFloat(state, 1);
                if (!audio) {
                    return PushBoolErrorTuple(
                        state, false, "Audio module is unavailable.");
                }
                if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f) {
                    return PushBoolErrorTuple(
                        state, false,
                        "Master volume must be between 0 and 1.");
                }
                const bool changed = audio->SetMasterVolume(volume);
                return PushBoolErrorTuple(
                    state, changed,
                    changed ? std::string{} : audio->GetLastError());
            });
    }

} // namespace Stratium::Scripting::Detail