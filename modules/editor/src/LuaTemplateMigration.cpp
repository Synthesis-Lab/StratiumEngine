#include "LuaTemplateMigration.hpp"

#include <utility>

namespace Stratium::Editor::Detail {

    bool MigrateGeneratedRigidbodyTemplate(std::string& contents)
    {
        constexpr std::string_view Marker =
            "-- Stratium Engine Rigidbody controller";
        constexpr std::string_view OldAssertion =
            "    assert(Stratium.Physics.get_body_state(self),\n"
            "        \"This script requires a 2D or 3D Rigidbody component\")\n";
        constexpr std::string_view Replacement =
            "    -- A Rigidbody is optional until movement is used.\n";

        std::string normalized;
        normalized.reserve(contents.size());
        for (std::size_t index = 0; index < contents.size(); ++index) {
            if (contents[index] == '\r') {
                if (index + 1 < contents.size() &&
                    contents[index + 1] == '\n') {
                    ++index;
                }
                normalized.push_back('\n');
            } else {
                normalized.push_back(contents[index]);
            }
        }
        if (!std::string_view{normalized}.starts_with(Marker)) {
            return false;
        }
        const auto assertion = normalized.find(OldAssertion);
        if (assertion == std::string::npos) {
            return false;
        }
        normalized.replace(
            assertion, OldAssertion.size(), Replacement);
        contents = std::move(normalized);
        return true;
    }

} // namespace Stratium::Editor::Detail
