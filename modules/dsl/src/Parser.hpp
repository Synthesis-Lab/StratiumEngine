#pragma once

#include "Token.hpp"

#include <optional>

namespace Stratium::DSL::Detail {

    struct ParseResult
    {
        std::optional<TypedProgram> program;
        std::vector<Diagnostic> diagnostics;
    };

    [[nodiscard]] ParseResult Parse(std::vector<Token> tokens);

} // namespace Stratium::DSL::Detail
