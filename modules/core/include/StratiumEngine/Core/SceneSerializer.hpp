#pragma once

#include "StratiumEngine/Core/World.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace Stratium {

    class SceneSerializer {
    public:
        static constexpr unsigned int CurrentVersion = 4;

        static bool Serialize(
            const World& world,
            std::string& output,
            std::string& error);
        static bool Deserialize(
            World& world,
            std::string_view input,
            std::string& error);
        static bool Save(
            const World& world,
            const std::filesystem::path& path,
            std::string& error);
        static bool Load(
            World& world,
            const std::filesystem::path& path,
            std::string& error);
    };

} // namespace Stratium
