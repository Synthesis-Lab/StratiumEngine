#include "Parser.hpp"

#include <array>
#include <utility>

namespace Stratium::DSL::Detail {
    namespace {

        class ParseAbort final
        {
        };

        class Parser
        {
        public:
            explicit Parser(std::vector<Token> tokens)
                : tokens_(std::move(tokens))
            {
            }

            ParseResult Run()
            {
                try {
                    result_.program = ParseProgram();
                } catch (const ParseAbort&) {
                }
                return std::move(result_);
            }

        private:
            [[nodiscard]] const Token& Current() const noexcept
            {
                return tokens_[position_];
            }

            [[nodiscard]] const Token& Previous() const noexcept
            {
                return tokens_[position_ - 1];
            }

            [[nodiscard]] bool AtEnd() const noexcept
            {
                return Current().kind == TokenKind::End;
            }

            const Token& Advance() noexcept
            {
                if (!AtEnd()) {
                    ++position_;
                }
                return Previous();
            }

            [[nodiscard]] bool Check(std::string_view text) const noexcept
            {
                return Current().text == text;
            }

            bool Match(std::string_view text) noexcept
            {
                if (!Check(text)) {
                    return false;
                }
                Advance();
                return true;
            }

            [[noreturn]] void Error(
                const SourceLocation& location,
                std::string message)
            {
                result_.diagnostics.push_back({
                    location, "DSL200", std::move(message)});
                throw ParseAbort{};
            }

            const Token& Expect(
                std::string_view text,
                std::string_view description)
            {
                if (!Check(text)) {
                    Error(Current().location,
                        "Expected " + std::string(description) + ".");
                }
                return Advance();
            }

            const Token& ExpectIdentifier(std::string_view description)
            {
                if (Current().kind != TokenKind::Identifier ||
                    IsReserved(Current().text) ||
                    IsInternalName(Current().text)) {
                    Error(Current().location,
                        "Expected " + std::string(description) + ".");
                }
                return Advance();
            }

            static bool IsReserved(std::string_view text) noexcept
            {
                static constexpr std::array reserved = {
                    "import", "component", "fn", "let", "var", "if", "else",
                    "while", "return", "true", "false", "as", "and",
                    "break", "do", "elseif", "end", "for", "function",
                    "in", "local", "nil", "not", "or", "repeat",
                    "then", "until", "goto"};
                for (const auto word : reserved) {
                    if (text == word) {
                        return true;
                    }
                }
                return false;
            }

            static bool IsInternalName(std::string_view text) noexcept
            {
                return text.starts_with("__stratium_dsl_");
            }

            TypedProgram ParseProgram()
            {
                TypedProgram program;
                while (!AtEnd() && Match("import")) {
                    program.imports.push_back(ParseImport(
                        Previous().location));
                }
                while (!AtEnd()) {
                    if (Check("import")) {
                        Error(Current().location,
                            "Import declarations must appear before component and function declarations.");
                    } else if (Match("component")) {
                        program.components.push_back(ParseComponent(
                            Previous().location));
                    } else if (Match("fn")) {
                        program.functions.push_back(ParseFunction(
                            Previous().location));
                    } else {
                        Error(Current().location,
                            "Expected a component or function declaration.");
                    }
                }
                return program;
            }

            ImportDeclaration ParseImport(const SourceLocation& location)
            {
                ImportDeclaration declaration;
                declaration.location = location;
                declaration.path.push_back(
                    ExpectIdentifier("module name after import").text);
                while (Match(".")) {
                    declaration.path.push_back(
                        ExpectIdentifier("submodule name after '.'").text);
                }
                Expect(";", "';' after import declaration");
                return declaration;
            }

            ComponentDeclaration ParseComponent(
                const SourceLocation& location)
            {
                ComponentDeclaration component;
                component.location = location;
                component.name = ExpectIdentifier("component name").text;
                Expect("{", "'{' after component name");
                while (!Check("}") && !AtEnd()) {
                    ComponentField field;
                    field.location = Current().location;
                    field.name = ExpectIdentifier("component field name").text;
                    Expect(":", "':' after component field name");
                    field.type = ParseType();
                    Expect(";", "';' after component field");
                    component.fields.push_back(std::move(field));
                }
                Expect("}", "'}' after component fields");
                return component;
            }

            FunctionDeclaration ParseFunction(
                const SourceLocation& location)
            {
                FunctionDeclaration function;
                function.location = location;
                function.name = ExpectIdentifier("function name").text;
                Expect("(", "'(' after function name");
                if (!Check(")")) {
                    do {
                        Parameter parameter;
                        parameter.location = Current().location;
                        parameter.name =
                            ExpectIdentifier("parameter name").text;
                        Expect(":", "':' after parameter name");
                        parameter.type = ParseType();
                        function.parameters.push_back(std::move(parameter));
                    } while (Match(","));
                }
                Expect(")", "')' after parameters");
                Expect("->", "'->' before return type");
                function.return_type = ParseType();
                function.body = ParseBlock();
                return function;
            }

            Type ParseType()
            {
                if (Current().kind != TokenKind::Identifier) {
                    Error(Current().location, "Expected a type name.");
                }
                const Token type_token = Advance();
                static constexpr std::pair<std::string_view, Type> types[] = {
                    {"void", Type::Void}, {"bool", Type::Bool},
                    {"i32", Type::I32}, {"u32", Type::U32},
                    {"f32", Type::F32}, {"f64", Type::F64},
                    {"string", Type::String}, {"Entity", Type::Entity},
                    {"Vec2", Type::Vec2}, {"Vec3", Type::Vec3},
                    {"Vec4", Type::Vec4}, {"Quat", Type::Quat}};
                for (const auto& [name, type] : types) {
                    if (type_token.text == name) {
                        return type;
                    }
                }
                Error(type_token.location,
                    "Unknown type '" + type_token.text + "'.");
            }

            std::vector<Statement> ParseBlock()
            {
                Expect("{", "'{' to begin a block");
                std::vector<Statement> statements;
                while (!Check("}") && !AtEnd()) {
                    statements.push_back(ParseStatement());
                }
                Expect("}", "'}' to end a block");
                return statements;
            }

            Statement ParseStatement()
            {
                if (Check("let") || Check("var")) {
                    return ParseLocal();
                }
                if (Match("return")) {
                    return ParseReturn(Previous().location);
                }
                if (Match("if")) {
                    return ParseIf(Previous().location);
                }
                if (Match("while")) {
                    return ParseWhile(Previous().location);
                }

                Statement statement;
                statement.location = Current().location;
                Expression expression = ParseExpression();
                if (Match("=")) {
                    if (expression.kind != ExpressionKind::Name &&
                        expression.kind != ExpressionKind::Member) {
                        Error(expression.location,
                            "Assignment target must be a local or field.");
                    }
                    statement.kind = StatementKind::Assignment;
                    statement.target = std::move(expression);
                    statement.expression = ParseExpression();
                } else {
                    statement.kind = StatementKind::Expression;
                    statement.expression = std::move(expression);
                }
                Expect(";", "';' after statement");
                return statement;
            }

            Statement ParseLocal()
            {
                const Token declaration = Advance();
                Statement statement;
                statement.kind = StatementKind::Local;
                statement.location = declaration.location;
                statement.is_mutable = declaration.text == "var";
                statement.name = ExpectIdentifier("local variable name").text;
                if (Match(":")) {
                    statement.declared_type = ParseType();
                }
                Expect("=", "'=' before local initializer");
                statement.expression = ParseExpression();
                Expect(";", "';' after local declaration");
                return statement;
            }

            Statement ParseReturn(const SourceLocation& location)
            {
                Statement statement;
                statement.kind = StatementKind::Return;
                statement.location = location;
                if (!Check(";")) {
                    statement.has_expression = true;
                    statement.expression = ParseExpression();
                }
                Expect(";", "';' after return statement");
                return statement;
            }

            Statement ParseIf(const SourceLocation& location)
            {
                Statement statement;
                statement.kind = StatementKind::If;
                statement.location = location;
                statement.expression = ParseExpression();
                statement.body = ParseBlock();
                if (Match("else")) {
                    statement.alternative = ParseBlock();
                }
                return statement;
            }

            Statement ParseWhile(const SourceLocation& location)
            {
                Statement statement;
                statement.kind = StatementKind::While;
                statement.location = location;
                statement.expression = ParseExpression();
                statement.body = ParseBlock();
                return statement;
            }

            static int Precedence(std::string_view operation) noexcept
            {
                if (operation == "||") return 1;
                if (operation == "&&") return 2;
                if (operation == "==" || operation == "!=") return 3;
                if (operation == "<" || operation == "<=" ||
                    operation == ">" || operation == ">=") return 4;
                if (operation == "+" || operation == "-") return 5;
                if (operation == "*" || operation == "/" ||
                    operation == "%") return 6;
                return 0;
            }

            Expression ParseExpression(int minimum_precedence = 1)
            {
                Expression left = ParseUnary();
                while (true) {
                    const int precedence = Precedence(Current().text);
                    if (precedence < minimum_precedence) {
                        break;
                    }
                    const Token operation = Advance();
                    Expression right = ParseExpression(precedence + 1);
                    Expression binary;
                    binary.kind = ExpressionKind::Binary;
                    binary.location = left.location;
                    binary.value = operation.text;
                    binary.operands.push_back(std::move(left));
                    binary.operands.push_back(std::move(right));
                    left = std::move(binary);
                }
                return left;
            }

            Expression ParseUnary()
            {
                if (Check("!") || Check("-")) {
                    const Token operation = Advance();
                    Expression unary;
                    unary.kind = ExpressionKind::Unary;
                    unary.location = operation.location;
                    unary.value = operation.text;
                    unary.operands.push_back(ParseUnary());
                    return unary;
                }
                return ParsePostfix();
            }

            Expression ParsePostfix()
            {
                Expression expression = ParsePrimary();
                while (true) {
                    if (Match(".")) {
                        const Token member = ExpectIdentifier("field name");
                        Expression access;
                        access.kind = ExpressionKind::Member;
                        access.location = expression.location;
                        access.value = member.text;
                        access.operands.push_back(std::move(expression));
                        expression = std::move(access);
                    } else if (Match("(")) {
                        Expression call;
                        call.kind = ExpressionKind::Call;
                        call.location = expression.location;
                        call.operands.push_back(std::move(expression));
                        if (!Check(")")) {
                            do {
                                call.operands.push_back(ParseExpression());
                            } while (Match(","));
                        }
                        Expect(")", "')' after arguments");
                        expression = std::move(call);
                    } else if (Match("as")) {
                        Expression cast;
                        cast.kind = ExpressionKind::Cast;
                        cast.location = expression.location;
                        cast.operands.push_back(std::move(expression));
                        cast.cast_type = ParseType();
                        expression = std::move(cast);
                    } else {
                        return expression;
                    }
                }
            }

            Expression ParsePrimary()
            {
                const Token token = Current();
                if (token.kind == TokenKind::Number) {
                    Advance();
                    Expression expression;
                    expression.kind = ExpressionKind::Literal;
                    expression.location = token.location;
                    expression.literal_kind = token.is_float
                        ? LiteralKind::Float : LiteralKind::Integer;
                    expression.value = token.text;
                    return expression;
                }
                if (token.kind == TokenKind::String) {
                    Advance();
                    Expression expression;
                    expression.kind = ExpressionKind::Literal;
                    expression.location = token.location;
                    expression.literal_kind = LiteralKind::String;
                    expression.value = token.text;
                    return expression;
                }
                if (Check("true") || Check("false")) {
                    Advance();
                    Expression expression;
                    expression.kind = ExpressionKind::Literal;
                    expression.location = token.location;
                    expression.literal_kind = LiteralKind::Boolean;
                    expression.value = token.text;
                    return expression;
                }
                if (token.kind == TokenKind::Identifier &&
                    !IsReserved(token.text) &&
                    !IsInternalName(token.text)) {
                    Advance();
                    Expression expression;
                    expression.kind = ExpressionKind::Name;
                    expression.location = token.location;
                    expression.value = token.text;
                    return expression;
                }
                if (Match("(")) {
                    Expression expression = ParseExpression();
                    Expect(")", "')' after expression");
                    return expression;
                }
                Error(token.location, "Expected an expression.");
            }

            std::vector<Token> tokens_;
            std::size_t position_ = 0;
            ParseResult result_;
        };

    } // namespace

    ParseResult Parse(std::vector<Token> tokens)
    {
        return Parser(std::move(tokens)).Run();
    }

} // namespace Stratium::DSL::Detail
