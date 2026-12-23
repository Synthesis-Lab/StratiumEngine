#pragma once

#include "StratiumEngine/DSL/TypedProgram.hpp"

#include <vector>

namespace Stratium::DSL::Detail {

    struct TypeCheckResult
    {
        TypedProgram program;
        std::vector<Diagnostic> diagnostics;
    };

    [[nodiscard]] TypeCheckResult CheckTypes(TypedProgram program);

} // namespace Stratium::DSL::Detail
