#pragma once

#include "StratiumEngine/DSL/Compiler.hpp"

namespace Stratium::DSL::Detail {

    [[nodiscard]] GeneratedProgram GenerateLuaSource(
        const TypedProgram& program);

} // namespace Stratium::DSL::Detail
