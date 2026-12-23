#include "Token.hpp"

#include <cctype>
#include <cstdint>
#include <string_view>

namespace Stratium::DSL::Detail {
    namespace {

        class Lexer
        {
        public:
            Lexer(std::string_view source, std::string_view source_name)
                : source_(source), source_name_(source_name)
            {
            }

            LexResult Run()
            {
                while (!AtEnd()) {
                    SkipWhitespaceAndComments();
                    if (AtEnd()) {
                        break;
                    }

                    const SourceLocation location = Location();
                    const char character = Peek();
                    if (IsIdentifierStart(character)) {
                        ScanIdentifier(location);
                    } else if (IsDigit(character)) {
                        ScanNumber(location);
                    } else if (character == '"') {
                        ScanString(location);
                    } else {
                        ScanSymbol(location);
                    }
                }

                result_.tokens.push_back({
                    TokenKind::End, {}, Location(), false});
                return std::move(result_);
            }

        private:
            [[nodiscard]] bool AtEnd() const noexcept
            {
                return offset_ >= source_.size();
            }

            [[nodiscard]] char Peek(std::size_t lookahead = 0) const noexcept
            {
                const std::size_t index = offset_ + lookahead;
                return index < source_.size() ? source_[index] : '\0';
            }

            char Advance() noexcept
            {
                if (AtEnd()) {
                    return '\0';
                }
                const char character = source_[offset_++];
                if (character == '\n') {
                    ++line_;
                    column_ = 1;
                } else {
                    ++column_;
                }
                return character;
            }

            [[nodiscard]] SourceLocation Location() const
            {
                return {source_name_, line_, column_};
            }

            static bool IsDigit(char character) noexcept
            {
                return character >= '0' && character <= '9';
            }

            static bool IsIdentifierStart(char character) noexcept
            {
                return (character >= 'a' && character <= 'z') ||
                    (character >= 'A' && character <= 'Z') ||
                    character == '_';
            }

            static bool IsIdentifierPart(char character) noexcept
            {
                return IsIdentifierStart(character) || IsDigit(character);
            }

            void AddDiagnostic(
                const SourceLocation& location,
                std::string code,
                std::string message)
            {
                result_.diagnostics.push_back({
                    location, std::move(code), std::move(message)});
            }

            void SkipWhitespaceAndComments()
            {
                while (!AtEnd()) {
                    const auto character =
                        static_cast<unsigned char>(Peek());
                    if (std::isspace(character)) {
                        Advance();
                    } else if (Peek() == '/' && Peek(1) == '/') {
                        while (!AtEnd() && Peek() != '\n') {
                            Advance();
                        }
                    } else {
                        return;
                    }
                }
            }

            void ScanIdentifier(const SourceLocation& location)
            {
                const std::size_t begin = offset_;
                Advance();
                while (IsIdentifierPart(Peek())) {
                    Advance();
                }
                result_.tokens.push_back({TokenKind::Identifier,
                    std::string(source_.substr(begin, offset_ - begin)),
                    location, false});
            }

            void ScanNumber(const SourceLocation& location)
            {
                const std::size_t begin = offset_;
                while (IsDigit(Peek())) {
                    Advance();
                }

                bool is_float = false;
                if (Peek() == '.' && IsDigit(Peek(1))) {
                    is_float = true;
                    Advance();
                    while (IsDigit(Peek())) {
                        Advance();
                    }
                }

                if (Peek() == 'e' || Peek() == 'E') {
                    is_float = true;
                    Advance();
                    if (Peek() == '+' || Peek() == '-') {
                        Advance();
                    }
                    if (!IsDigit(Peek())) {
                        AddDiagnostic(location, "DSL100",
                            "Malformed exponent in numeric literal.");
                    } else {
                        while (IsDigit(Peek())) {
                            Advance();
                        }
                    }
                }

                result_.tokens.push_back({TokenKind::Number,
                    std::string(source_.substr(begin, offset_ - begin)),
                    location, is_float});
            }

            void ScanString(const SourceLocation& location)
            {
                Advance();
                std::string value;
                bool terminated = false;
                bool newline_error = false;
                while (!AtEnd()) {
                    const char character = Advance();
                    if (character == '"') {
                        terminated = true;
                        break;
                    }
                    if (character == '\n' || character == '\r') {
                        AddDiagnostic(location, "DSL101",
                            "String literals cannot contain a raw newline.");
                        newline_error = true;
                        break;
                    }
                    if (character != '\\') {
                        value.push_back(character);
                        continue;
                    }

                    if (AtEnd()) {
                        break;
                    }
                    const char escaped = Advance();
                    switch (escaped) {
                    case '"': value.push_back('"'); break;
                    case '\\': value.push_back('\\'); break;
                    case 'n': value.push_back('\n'); break;
                    case 'r': value.push_back('\r'); break;
                    case 't': value.push_back('\t'); break;
                    case '0': value.push_back('\0'); break;
                    default:
                        AddDiagnostic(location, "DSL102",
                            "Unsupported escape sequence in string literal.");
                        value.push_back(escaped);
                        break;
                    }
                }

                if (!terminated && !newline_error) {
                    AddDiagnostic(location, "DSL103",
                        "Unterminated string literal.");
                }
                if (terminated && !IsValidUtf8(value)) {
                    AddDiagnostic(location, "DSL104",
                        "String literals must contain valid UTF-8.");
                }
                result_.tokens.push_back({
                    TokenKind::String, std::move(value), location, false});
            }

            static bool IsValidUtf8(std::string_view text) noexcept
            {
                std::size_t index = 0;
                while (index < text.size()) {
                    const auto first =
                        static_cast<unsigned char>(text[index]);
                    if (first <= 0x7f) {
                        ++index;
                        continue;
                    }

                    std::size_t length = 0;
                    std::uint32_t code_point = 0;
                    if ((first & 0xe0) == 0xc0) {
                        length = 2;
                        code_point = first & 0x1f;
                    } else if ((first & 0xf0) == 0xe0) {
                        length = 3;
                        code_point = first & 0x0f;
                    } else if ((first & 0xf8) == 0xf0) {
                        length = 4;
                        code_point = first & 0x07;
                    } else {
                        return false;
                    }
                    if (index + length > text.size()) {
                        return false;
                    }
                    for (std::size_t continuation = 1;
                         continuation < length; ++continuation) {
                        const auto next = static_cast<unsigned char>(
                            text[index + continuation]);
                        if ((next & 0xc0) != 0x80) {
                            return false;
                        }
                        code_point = (code_point << 6) | (next & 0x3f);
                    }
                    if ((length == 2 && code_point < 0x80) ||
                        (length == 3 && code_point < 0x800) ||
                        (length == 4 && code_point < 0x10000) ||
                        code_point > 0x10ffff ||
                        (code_point >= 0xd800 && code_point <= 0xdfff)) {
                        return false;
                    }
                    index += length;
                }
                return true;
            }

            void ScanSymbol(const SourceLocation& location)
            {
                static constexpr std::string_view double_symbols[] = {
                    "->", "==", "!=", "<=", ">=", "&&", "||"};
                for (const auto symbol : double_symbols) {
                    if (source_.substr(offset_, symbol.size()) == symbol) {
                        for (std::size_t index = 0; index < symbol.size(); ++index) {
                            Advance();
                        }
                        result_.tokens.push_back({TokenKind::Symbol,
                            std::string(symbol), location, false});
                        return;
                    }
                }

                constexpr std::string_view single_symbols =
                    "{}():;,.-+*/%!=<>";
                const char character = Advance();
                if (single_symbols.find(character) == std::string_view::npos) {
                    AddDiagnostic(location, "DSL105",
                        "Unexpected character in source.");
                    return;
                }
                result_.tokens.push_back({TokenKind::Symbol,
                    std::string(1, character), location, false});
            }

            std::string_view source_;
            std::string source_name_;
            std::size_t offset_ = 0;
            std::size_t line_ = 1;
            std::size_t column_ = 1;
            LexResult result_;
        };

    } // namespace

    LexResult Lex(
        std::string_view source,
        std::string_view source_name)
    {
        return Lexer(source, source_name).Run();
    }

} // namespace Stratium::DSL::Detail
