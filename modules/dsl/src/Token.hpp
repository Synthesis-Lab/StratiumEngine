#pragma once

#include "StratiumEngine/DSL/TypedProgram.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace Stratium::DSL::Detail {

    enum class TokenKind
    {
        Identifier,
        Number,
        String,
        Symbol,
        End
    };

    struct Token
    {
        TokenKind kind = TokenKind::End;
        std::string text;
        SourceLocation location;
        bool is_float = false;
    };

    struct LexResult
    {
        std::vector<Token> tokens;
        std::vector<Diagnostic> diagnostics;
    };

    [[nodiscard]] LexResult Lex(
        std::string_view source,
        std::string_view source_name);

} // namespace Stratium::DSL::Detail
