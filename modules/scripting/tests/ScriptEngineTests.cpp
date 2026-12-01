#include "StratiumEngine/Core/World.hpp"
#include "StratiumEngine/Scripting/ScriptEngine.hpp"

#include <cstdlib>
#include <iostream>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestWorldBindingsAndRestrictedLibraries()
    {
        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        Check(scripting.Initialize(world), "script engine should initialize");
        Check(scripting.IsInitialized(), "script engine should report initialized state");

        const char* source = R"(
            assert(io == nil)
            assert(os == nil)
            assert(debug == nil)
            assert(package == nil)
            assert(dofile == nil)
            assert(loadfile == nil)

            local entity = Stratium.create_entity()
            assert(entity.index >= 0)
            assert(Stratium.set_position(entity, 2.0, 3.0, 4.0))
            local position = Stratium.get_position(entity)
            assert(position.x == 2.0 and position.y == 3.0 and position.z == 4.0)
            assert(Stratium.destroy_entity(entity))
            assert(Stratium.get_position(entity) == nil)
        )";
        Check(scripting.Execute(source, "world-bindings-test"),
            "Lua should manipulate World through the supported API");
        Check(world.EntityCount() == 0, "Lua entity destruction should update World");
        scripting.Shutdown();
        Check(!scripting.IsInitialized(), "script engine should shut down cleanly");
    }

    void TestScriptErrorsAndLifecycle()
    {
        Stratium::World world;
        Stratium::Scripting::ScriptEngine scripting;
        Check(!scripting.Execute("return true"), "execution before initialization should fail");
        Check(!scripting.GetLastError().empty(), "uninitialized execution should report an error");

        Check(scripting.Initialize(world), "script engine should initialize for error tests");
        Check(!scripting.Initialize(world), "double initialization should be rejected");
        Check(!scripting.GetLastError().empty(), "double initialization should report an error");

        Check(!scripting.Execute("this is not valid Lua", "syntax-error-test"),
            "syntax errors should be returned to the caller");
        Check(scripting.GetLastError().find("syntax-error-test") != std::string::npos,
            "script errors should include the chunk name");
        Check(scripting.Execute("local value = 2 + 3; assert(value == 5)"),
            "a valid script should execute after a previous script error");
        Check(scripting.GetLastError().empty(), "successful execution should clear prior errors");
    }

} // namespace

int main()
{
    TestWorldBindingsAndRestrictedLibraries();
    TestScriptErrorsAndLifecycle();
    std::cout << "Scripting tests passed.\n";
    return EXIT_SUCCESS;
}
