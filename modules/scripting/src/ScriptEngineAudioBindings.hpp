#pragma once

#include "StratiumEngine/Audio/AudioEngine.hpp"
#include "LuaCApi.hpp"

#include <functional>
#include <string>

namespace Stratium::Scripting::Detail {

    using AudioSoundLoader = std::function<Audio::SoundHandle(
        const std::string&, std::string&)>;
    using AudioSoundLookup = std::function<Audio::SoundHandle(
        const std::string&)>;

    void PushAudioModule(
        lua_State* lua, Audio::AudioEngine* audio,
        AudioSoundLoader load_sound, AudioSoundLookup find_sound);

} // namespace Stratium::Scripting::Detail