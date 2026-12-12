#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace Stratium {

    class JsonDataSerializer {
    public:
        static constexpr unsigned int CurrentVersion = 1;

        static bool Serialize(
            const nlohmann::json& data,
            std::string& output,
            std::string& error);
        static bool Deserialize(
            std::string_view input,
            nlohmann::json& output,
            std::string& error);
    };

} // namespace Stratium
