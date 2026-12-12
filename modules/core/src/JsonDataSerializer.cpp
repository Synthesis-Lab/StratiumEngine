#include "StratiumEngine/Core/JsonDataSerializer.hpp"

#include <cstdint>
#include <utility>

namespace Stratium {
    namespace {

        constexpr std::string_view DataFormat = "stratium.data";

    } // namespace

    bool JsonDataSerializer::Serialize(
        const nlohmann::json& data,
        std::string& output,
        std::string& error)
    {
        try {
            const nlohmann::json document{
                {"format", DataFormat},
                {"version", CurrentVersion},
                {"data", data}
            };
            std::string serialized = document.dump(2);
            output = std::move(serialized);
            error.clear();
            return true;
        } catch (const nlohmann::json::exception& exception) {
            error = exception.what();
            return false;
        }
    }

    bool JsonDataSerializer::Deserialize(
        std::string_view input,
        nlohmann::json& output,
        std::string& error)
    {
        nlohmann::json document;
        try {
            document = nlohmann::json::parse(input);
        } catch (const nlohmann::json::parse_error& exception) {
            error = exception.what();
            return false;
        }

        if (!document.is_object()) {
            error = "JSON data document must be an object.";
            return false;
        }
        if (!document.contains("format") || !document["format"].is_string() ||
            document["format"].get<std::string>() != DataFormat) {
            error = "JSON data document has an invalid or missing format identifier.";
            return false;
        }
        if (!document.contains("version")) {
            error = "JSON data document is missing its schema version.";
            return false;
        }

        const auto& version = document["version"];
        std::uint64_t parsed_version = 0;
        if (version.is_number_unsigned()) {
            parsed_version = version.get<std::uint64_t>();
        } else if (version.is_number_integer()) {
            const auto signed_version = version.get<std::int64_t>();
            if (signed_version <= 0) {
                error = "JSON data document version must be a positive integer.";
                return false;
            }
            parsed_version = static_cast<std::uint64_t>(signed_version);
        } else {
            error = "JSON data document version must be an integer.";
            return false;
        }
        if (parsed_version != CurrentVersion) {
            error = "Unsupported JSON data document version: " +
                    std::to_string(parsed_version) + ".";
            return false;
        }
        if (!document.contains("data")) {
            error = "JSON data document is missing its data payload.";
            return false;
        }

        nlohmann::json parsed_data = document["data"];
        output = std::move(parsed_data);
        error.clear();
        return true;
    }

} // namespace Stratium
