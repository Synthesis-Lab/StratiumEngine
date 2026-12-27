#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Stratium::DSL {

    enum class Type
    {
        Invalid,
        Void,
        Bool,
        I32,
        U32,
        F32,
        F64,
        String,
        Entity,
        Vec2,
        Vec3,
        Vec4,
        Quat
    };

    struct SourceLocation
    {
        std::string source;
        std::size_t line = 1;
        std::size_t column = 1;
    };

    struct Diagnostic
    {
        SourceLocation location;
        std::string code;
        std::string message;
    };

    enum class ExpressionKind
    {
        Literal,
        Name,
        Member,
        Call,
        Unary,
        Binary,
        Cast
    };

    enum class LiteralKind
    {
        Boolean,
        Integer,
        Float,
        String
    };

    struct Expression
    {
        ExpressionKind kind = ExpressionKind::Literal;
        SourceLocation location;
        Type type = Type::Invalid;
        Type cast_type = Type::Invalid;
        LiteralKind literal_kind = LiteralKind::Boolean;
        std::string value;
        std::vector<Expression> operands;
    };

    enum class StatementKind
    {
        Local,
        Assignment,
        Expression,
        Return,
        If,
        While
    };

    struct Statement
    {
        StatementKind kind = StatementKind::Expression;
        SourceLocation location;
        std::string name;
        std::optional<Type> declared_type;
        bool is_mutable = false;
        bool has_expression = false;
        Expression expression;
        Expression target;
        std::vector<Statement> body;
        std::vector<Statement> alternative;
    };

    struct ComponentField
    {
        std::string name;
        Type type = Type::Invalid;
        SourceLocation location;
    };

    struct ComponentDeclaration
    {
        std::string name;
        SourceLocation location;
        std::vector<ComponentField> fields;
    };

    struct Parameter
    {
        std::string name;
        Type type = Type::Invalid;
        SourceLocation location;
    };

    struct FunctionDeclaration
    {
        std::string name;
        SourceLocation location;
        std::vector<Parameter> parameters;
        Type return_type = Type::Invalid;
        std::vector<Statement> body;
    };

    struct ImportDeclaration
    {
        std::vector<std::string> path;
        SourceLocation location;
    };

    struct TypedProgram
    {
        std::vector<ImportDeclaration> imports;
        std::vector<ComponentDeclaration> components;
        std::vector<FunctionDeclaration> functions;
    };

    [[nodiscard]] const char* TypeName(Type type) noexcept;

} // namespace Stratium::DSL
