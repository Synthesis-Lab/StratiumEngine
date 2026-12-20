#include "LuaTemplateMigration.hpp"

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

} // namespace

int main()
{
    std::string crlf =
        "-- Stratium Engine Rigidbody controller\r\n"
        "local Stratium = require(\"stratium\")\r\n"
        "function on_start(self)\r\n"
        "    assert(Stratium.Physics.get_body_state(self),\r\n"
        "        \"This script requires a 2D or 3D Rigidbody component\")\r\n"
        "end\r\n";
    Check(
        Stratium::Editor::Detail::MigrateGeneratedRigidbodyTemplate(crlf),
        "generated CRLF Rigidbody template should migrate");
    Check(
        crlf.find("assert(Stratium.Physics") == std::string::npos &&
            crlf.find("A Rigidbody is optional") != std::string::npos &&
            crlf.find('\r') == std::string::npos,
        "migration should remove the assertion and normalize line endings");

    std::string custom =
        "-- User script\n"
        "function on_start(self)\n"
        "    assert(Stratium.Physics.get_body_state(self), \"custom\")\n"
        "end\n";
    Check(
        !Stratium::Editor::Detail::MigrateGeneratedRigidbodyTemplate(custom),
        "custom Lua scripts should not be rewritten");

    std::cout << "Lua template migration tests passed.\n";
    return EXIT_SUCCESS;
}
