#include "StratiumEngine/Core/JsonDataSerializer.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestArbitraryJsonDataRoundTrip()
    {
        const nlohmann::json source{
            {"profile", {
                {"name", "Commander"},
                {"level", 17},
                {"unlocked", nlohmann::json::array({"map-a", "map-b"})},
                {"settings", {
                    {"music", 0.65},
                    {"fullscreen", true}
                }}
            }},
            {"nullable", nullptr}
        };
        std::string serialized;
        std::string error;
        Check(Stratium::JsonDataSerializer::Serialize(source, serialized, error),
            "arbitrary JSON game data should serialize");
        Check(serialized.find("\"format\": \"stratium.data\"") !=
                  std::string::npos &&
              serialized.find("\"version\": 1") != std::string::npos,
            "data document should contain its format identifier and schema version");

        nlohmann::json restored;
        Check(Stratium::JsonDataSerializer::Deserialize(serialized, restored, error),
            error.c_str());
        Check(restored == source,
            "nested JSON game data should round-trip without type or value changes");
    }

    void TestInvalidDocumentsPreserveOutput()
    {
        const nlohmann::json original{{"keep", true}};
        nlohmann::json output = original;
        std::string error;

        Check(!Stratium::JsonDataSerializer::Deserialize(
                  R"({"format":"stratium.data","version":2,"data":{}})",
                  output, error),
            "unsupported data schema versions should be rejected");
        Check(error.find("version") != std::string::npos && output == original,
            "unsupported versions should report an error without changing output");

        Check(!Stratium::JsonDataSerializer::Deserialize(
                  R"({"format":"stratium.data","version":1,"data":)",
                  output, error),
            "malformed JSON syntax should fail");
        Check(!error.empty() && output == original,
            "malformed documents should report an error and preserve output");

        Check(!Stratium::JsonDataSerializer::Deserialize(
                  R"({"format":"stratium.data","version":1})",
                  output, error),
            "documents without a data payload should fail validation");
        Check(error.find("payload") != std::string::npos && output == original,
            "missing payload should be reported without changing output");
    }

} // namespace

int main()
{
    TestArbitraryJsonDataRoundTrip();
    TestInvalidDocumentsPreserveOutput();
    std::cout << "JSON data serializer tests passed.\n";
    return EXIT_SUCCESS;
}
