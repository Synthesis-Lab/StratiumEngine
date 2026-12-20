#pragma once

#include "StratiumEngine/Audio/AudioEngine.hpp"

#include <sol/sol.hpp>

#include <functional>
#include <string>

namespace Stratium::Scripting::Detail {

    using AudioSoundLoader = std::function<Audio::SoundHandle(
        const std::string&, std::string&)>;
    using AudioSoundLookup = std::function<Audio::SoundHandle(
        const std::string&)>;

    sol::table CreateAudioModule(
        sol::state& lua, Audio::AudioEngine* audio,
        AudioSoundLoader load_sound, AudioSoundLookup find_sound);

} // namespace Stratium::Scripting::Detail