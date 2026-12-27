#pragma once

#include "StratiumEngine/Scripting/DubsarCAbi.h"

#include <functional>
#include <string>

namespace Stratium {
    class InputManager;
    class World;
}

struct stratium_dubsar_context
{
    Stratium::World* world = nullptr;
    Stratium::InputManager* input = nullptr;
    std::function<void()> request_quit;
    std::string last_error;
};

namespace Stratium::Scripting::Detail {

    [[nodiscard]] stratium_dubsar_abi MakeDubsarAbi(
        stratium_dubsar_context* context) noexcept;

} // namespace Stratium::Scripting::Detail
