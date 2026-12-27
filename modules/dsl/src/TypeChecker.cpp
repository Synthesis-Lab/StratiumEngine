#include "TypeChecker.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Stratium::DSL::Detail {
    namespace {

        struct FunctionSignature
        {
            std::vector<Type> parameters;
            Type result = Type::Invalid;
        };

        struct Binding
        {
            Type type = Type::Invalid;
            bool is_mutable = false;
        };

        using SignatureTable =
            std::unordered_map<std::string, std::vector<FunctionSignature>>;

        bool IsInteger(Type type) noexcept
        {
            return type == Type::I32 || type == Type::U32;
        }

        bool IsFloat(Type type) noexcept
        {
            return type == Type::F32 || type == Type::F64;
        }

        bool IsNumeric(Type type) noexcept
        {
            return IsInteger(type) || IsFloat(type);
        }

        bool IsComparable(Type type) noexcept
        {
            return type != Type::Invalid && type != Type::Void;
        }

        SignatureTable MakeSignatures()
        {
            SignatureTable signatures;
            const auto add = [&signatures](
                                 std::string name,
                                 std::vector<Type> parameters,
                                 Type result) {
                signatures[std::move(name)].push_back(
                    {std::move(parameters), result});
            };

            add("runtime.quit", {}, Type::Void);
            add("math.vec2", {Type::F32, Type::F32}, Type::Vec2);
            add("math.vec3",
                {Type::F32, Type::F32, Type::F32}, Type::Vec3);
            add("math.vec4",
                {Type::F32, Type::F32, Type::F32, Type::F32}, Type::Vec4);
            add("math.quat",
                {Type::F32, Type::F32, Type::F32, Type::F32}, Type::Quat);
            add("math.length", {Type::Vec2}, Type::F32);
            add("math.length", {Type::Vec3}, Type::F32);
            add("math.length", {Type::Vec4}, Type::F32);
            add("entity.create", {Type::String}, Type::Entity);
            add("entity.destroy", {Type::Entity}, Type::Bool);
            add("entity.is_alive", {Type::Entity}, Type::Bool);
            add("input.is_key_down", {Type::String}, Type::Bool);
            add("input.was_key_pressed", {Type::String}, Type::Bool);
            add("transform.get_position", {Type::Entity}, Type::Vec3);
            add("transform.set_position",
                {Type::Entity, Type::Vec3}, Type::Bool);
            add("transform.translate",
                {Type::Entity, Type::Vec3}, Type::Bool);
            return signatures;
        }

        bool IsApprovedEngineModule(std::string_view module_name) noexcept
        {
            return module_name == "runtime" ||
                   module_name == "math" ||
                   module_name == "entity" ||
                   module_name == "input" ||
                   module_name == "transform";
        }

        std::string JoinImportPath(const std::vector<std::string>& path)
        {
            std::string joined;
            for (std::size_t index = 0; index < path.size(); ++index) {
                if (index > 0) {
                    joined.push_back('.');
                }
                joined += path[index];
            }
            return joined;
        }

        class TypeChecker
        {
        public:
            explicit TypeChecker(TypedProgram program)
                : program_(std::move(program)),
                  signatures_(MakeSignatures())
            {
            }

            TypeCheckResult Run()
            {
                CheckImports();
                CheckDeclarations();
                for (auto& function : program_.functions) {
                    CheckFunction(function);
                }
                return {std::move(program_), std::move(diagnostics_)};
            }

        private:
            void AddDiagnostic(
                const SourceLocation& location,
                std::string code,
                std::string message)
            {
                diagnostics_.push_back({
                    location, std::move(code), std::move(message)});
            }

            void CheckImports()
            {
                std::unordered_set<std::string> seen;
                for (const auto& import_decl : program_.imports) {
                    const std::string joined = JoinImportPath(import_decl.path);
                    if (!seen.insert(joined).second) {
                        AddDiagnostic(import_decl.location, "DSL300",
                            "Duplicate import '" + joined + "'.");
                        continue;
                    }
                    if (import_decl.path.empty() ||
                        import_decl.path.front() != "stratium") {
                        AddDiagnostic(import_decl.location, "DSL323",
                            "Unknown module '" + joined + "'.");
                        continue;
                    }
                    if (import_decl.path.size() == 1) {
                        stratium_imported_ = true;
                        continue;
                    }
                    if (import_decl.path.size() == 2 &&
                        IsApprovedEngineModule(import_decl.path[1])) {
                        imported_modules_.insert(import_decl.path[1]);
                        continue;
                    }
                    AddDiagnostic(import_decl.location, "DSL323",
                        "Unknown or unapproved engine module '" + joined +
                            "'.");
                }
            }

            void CheckDeclarations()
            {
                std::unordered_map<std::string, SourceLocation> components;
                for (const auto& component : program_.components) {
                    if (!components.emplace(component.name, component.location)
                             .second) {
                        AddDiagnostic(component.location, "DSL300",
                            "Duplicate component '" + component.name + "'.");
                    }
                    std::unordered_map<std::string, bool> fields;
                    for (const auto& field : component.fields) {
                        if (!fields.emplace(field.name, true).second) {
                            AddDiagnostic(field.location, "DSL300",
                                "Duplicate field '" + field.name +
                                    "' in component '" + component.name +
                                    "'.");
                        }
                        if (field.type == Type::Void ||
                            field.type == Type::Invalid) {
                            AddDiagnostic(field.location, "DSL301",
                                "Component fields cannot have type void.");
                        }
                    }
                }

                for (const auto& function : program_.functions) {
                    const auto duplicate = signatures_.contains(function.name);
                    auto [iterator, inserted] = user_signatures_.emplace(
                        function.name,
                        FunctionSignature{{}, function.return_type});
                    if (duplicate || !inserted) {
                        AddDiagnostic(function.location, "DSL300",
                            "Duplicate or reserved function '" +
                                function.name + "'.");
                        continue;
                    }
                    auto& signature = iterator->second;
                    for (const auto& parameter : function.parameters) {
                        if (parameter.type == Type::Void) {
                            AddDiagnostic(parameter.location, "DSL301",
                                "Function parameters cannot have type void.");
                        }
                        signature.parameters.push_back(parameter.type);
                    }
                }
            }

            void CheckFunction(FunctionDeclaration& function)
            {
                scopes_.clear();
                scopes_.emplace_back();
                for (const auto& parameter : function.parameters) {
                    if (!scopes_.back().emplace(parameter.name,
                            Binding{parameter.type, false}).second) {
                        AddDiagnostic(parameter.location, "DSL302",
                            "Duplicate parameter '" + parameter.name + "'.");
                    }
                }
                CheckStatements(function.body, false, function.return_type);
                if (function.return_type != Type::Void &&
                    !AlwaysReturns(function.body)) {
                    AddDiagnostic(function.location, "DSL303",
                        "Function '" + function.name +
                            "' must return a value on every path.");
                }
            }

            static bool AlwaysReturns(const std::vector<Statement>& statements)
            {
                for (const auto& statement : statements) {
                    if (statement.kind == StatementKind::Return) {
                        return true;
                    }
                    if (statement.kind == StatementKind::If &&
                        !statement.alternative.empty() &&
                        AlwaysReturns(statement.body) &&
                        AlwaysReturns(statement.alternative)) {
                        return true;
                    }
                }
                return false;
            }

            void CheckStatements(
                std::vector<Statement>& statements,
                bool create_scope,
                Type return_type)
            {
                if (create_scope) {
                    scopes_.emplace_back();
                }
                for (auto& statement : statements) {
                    CheckStatement(statement, return_type);
                }
                if (create_scope) {
                    scopes_.pop_back();
                }
            }

            void CheckStatement(Statement& statement, Type return_type)
            {
                switch (statement.kind) {
                case StatementKind::Local:
                    CheckLocal(statement);
                    break;
                case StatementKind::Assignment:
                    CheckAssignment(statement);
                    break;
                case StatementKind::Expression:
                    CheckExpression(statement.expression);
                    if (statement.expression.kind != ExpressionKind::Call) {
                        AddDiagnostic(statement.location, "DSL304",
                            "Only function calls may be used as expression statements.");
                    }
                    break;
                case StatementKind::Return:
                    CheckReturn(statement, return_type);
                    break;
                case StatementKind::If:
                    if (CheckExpression(statement.expression) != Type::Bool) {
                        AddDiagnostic(statement.expression.location, "DSL305",
                            "An if condition must have type bool.");
                    }
                    CheckStatements(statement.body, true, return_type);
                    CheckStatements(statement.alternative, true, return_type);
                    break;
                case StatementKind::While:
                    if (CheckExpression(statement.expression) != Type::Bool) {
                        AddDiagnostic(statement.expression.location, "DSL305",
                            "A while condition must have type bool.");
                    }
                    CheckStatements(statement.body, true, return_type);
                    break;
                }
            }

            void CheckLocal(Statement& statement)
            {
                if (scopes_.back().contains(statement.name)) {
                    AddDiagnostic(statement.location, "DSL306",
                        "Local '" + statement.name +
                            "' is already declared in this scope.");
                }
                const Type initializer_type = CheckExpression(
                    statement.expression, statement.declared_type);
                const Type local_type = statement.declared_type.value_or(
                    initializer_type);
                if (local_type == Type::Invalid || local_type == Type::Void) {
                    AddDiagnostic(statement.location, "DSL307",
                        "A local initializer must have a concrete value type.");
                    return;
                }
                if (statement.declared_type &&
                    initializer_type != Type::Invalid &&
                    initializer_type != *statement.declared_type) {
                    AddTypeMismatch(statement.expression.location,
                        *statement.declared_type, initializer_type);
                }
                statement.declared_type = local_type;
                scopes_.back().insert_or_assign(statement.name,
                    Binding{local_type, statement.is_mutable});
            }

            void CheckAssignment(Statement& statement)
            {
                const Type target_type = CheckLValue(statement.target);
                const Type value_type =
                    CheckExpression(statement.expression, target_type);
                if (target_type != Type::Invalid &&
                    value_type != Type::Invalid && target_type != value_type) {
                    AddTypeMismatch(statement.expression.location,
                        target_type, value_type);
                }
            }

            void CheckReturn(Statement& statement, Type return_type)
            {
                if (!statement.has_expression) {
                    if (return_type != Type::Void) {
                        AddDiagnostic(statement.location, "DSL308",
                            "A value-returning function must return a value.");
                    }
                    return;
                }
                const Type actual =
                    CheckExpression(statement.expression, return_type);
                if (return_type == Type::Void) {
                    AddDiagnostic(statement.location, "DSL308",
                        "A void function cannot return a value.");
                } else if (actual != Type::Invalid && actual != return_type) {
                    AddTypeMismatch(statement.expression.location,
                        return_type, actual);
                }
            }

            Type CheckLValue(Expression& expression)
            {
                if (expression.kind == ExpressionKind::Name) {
                    const Binding* binding = FindBinding(expression.value);
                    if (binding == nullptr) {
                        AddDiagnostic(expression.location, "DSL309",
                            "Unknown local '" + expression.value + "'.");
                        return Type::Invalid;
                    }
                    if (!binding->is_mutable) {
                        AddDiagnostic(expression.location, "DSL310",
                            "Cannot assign to immutable local '" +
                                expression.value + "'.");
                    }
                    expression.type = binding->type;
                    return binding->type;
                }
                if (expression.kind == ExpressionKind::Member &&
                    !expression.operands.empty()) {
                    Expression* root = &expression;
                    while (root->kind == ExpressionKind::Member &&
                        !root->operands.empty()) {
                        root = &root->operands.front();
                    }
                    if (root->kind != ExpressionKind::Name) {
                        AddDiagnostic(expression.location, "DSL311",
                            "Only local vector fields are assignable in this language slice.");
                        return Type::Invalid;
                    }
                    const Binding* binding = FindBinding(root->value);
                    if (binding == nullptr) {
                        AddDiagnostic(root->location, "DSL309",
                            "Unknown local '" + root->value + "'.");
                        return Type::Invalid;
                    }
                    if (!binding->is_mutable) {
                        AddDiagnostic(root->location, "DSL310",
                            "Cannot assign through immutable local '" +
                                root->value + "'.");
                    }
                    const Type member_type = CheckExpression(expression);
                    return member_type;
                }
                AddDiagnostic(expression.location, "DSL311",
                    "Only a mutable local or its vector field can be assigned.");
                return Type::Invalid;
            }

            Type CheckExpression(
                Expression& expression,
                std::optional<Type> expected = std::nullopt)
            {
                switch (expression.kind) {
                case ExpressionKind::Literal:
                    return CheckLiteral(expression, expected);
                case ExpressionKind::Name: {
                    const Binding* binding = FindBinding(expression.value);
                    if (binding == nullptr) {
                        AddDiagnostic(expression.location, "DSL312",
                            "Unknown local '" + expression.value + "'.");
                        return Type::Invalid;
                    }
                    expression.type = binding->type;
                    return expression.type;
                }
                case ExpressionKind::Member:
                    return CheckMember(expression);
                case ExpressionKind::Call:
                    return CheckCall(expression);
                case ExpressionKind::Unary:
                    return CheckUnary(expression);
                case ExpressionKind::Binary:
                    return CheckBinary(expression);
                case ExpressionKind::Cast:
                    return CheckCast(expression);
                }
                return Type::Invalid;
            }

            Type CheckLiteral(
                Expression& expression,
                std::optional<Type> expected)
            {
                if (expression.literal_kind == LiteralKind::Boolean) {
                    expression.type = Type::Bool;
                    return expression.type;
                }
                if (expression.literal_kind == LiteralKind::String) {
                    expression.type = Type::String;
                    return expression.type;
                }

                if (expression.literal_kind == LiteralKind::Integer) {
                    std::uint64_t value = 0;
                    const auto parsed = std::from_chars(
                        expression.value.data(),
                        expression.value.data() + expression.value.size(),
                        value);
                    if (parsed.ec != std::errc{} ||
                        parsed.ptr != expression.value.data() +
                            expression.value.size()) {
                        AddDiagnostic(expression.location, "DSL313",
                            "Integer literal is outside the supported range.");
                        return Type::Invalid;
                    }
                    if (expected == Type::I32) {
                        if (value > static_cast<std::uint64_t>(
                                std::numeric_limits<std::int32_t>::max())) {
                            AddDiagnostic(expression.location, "DSL313",
                                "Integer literal does not fit in i32.");
                            return Type::Invalid;
                        }
                        expression.type = Type::I32;
                    } else if (expected == Type::U32) {
                        if (value > std::numeric_limits<std::uint32_t>::max()) {
                            AddDiagnostic(expression.location, "DSL313",
                                "Integer literal does not fit in u32.");
                            return Type::Invalid;
                        }
                        expression.type = Type::U32;
                    } else if (IsFloat(expected.value_or(Type::Invalid))) {
                        expression.type = *expected;
                    } else if (expected) {
                        AddTypeMismatch(expression.location, *expected, Type::I32);
                        return Type::Invalid;
                    } else if (value <= static_cast<std::uint64_t>(
                                   std::numeric_limits<std::int32_t>::max())) {
                        expression.type = Type::I32;
                    } else {
                        AddDiagnostic(expression.location, "DSL313",
                            "Uncontextualized integer literal must fit in i32.");
                        return Type::Invalid;
                    }
                    return expression.type;
                }

                double value = 0.0;
                const auto parsed = std::from_chars(
                    expression.value.data(),
                    expression.value.data() + expression.value.size(), value,
                    std::chars_format::general);
                if (parsed.ec != std::errc{} ||
                    parsed.ptr != expression.value.data() +
                        expression.value.size() || !std::isfinite(value)) {
                    AddDiagnostic(expression.location, "DSL313",
                        "Floating-point literal is outside the supported range.");
                    return Type::Invalid;
                }
                if (expected == Type::F64) {
                    expression.type = Type::F64;
                } else if (expected == Type::F32 || !expected) {
                    if (std::abs(value) > std::numeric_limits<float>::max()) {
                        AddDiagnostic(expression.location, "DSL313",
                            "Floating-point literal does not fit in f32.");
                        return Type::Invalid;
                    }
                    expression.type = Type::F32;
                } else {
                    AddTypeMismatch(expression.location, *expected, Type::F32);
                    return Type::Invalid;
                }
                return expression.type;
            }

            Type CheckMember(Expression& expression)
            {
                if (expression.operands.empty()) {
                    return Type::Invalid;
                }
                const Type base = CheckExpression(expression.operands.front());
                const std::string_view member = expression.value;
                const bool xyz = member == "x" || member == "y" ||
                    member == "z";
                const bool xyzw = xyz || member == "w";
                const bool valid =
                    ((base == Type::Vec2) &&
                        (member == "x" || member == "y")) ||
                    ((base == Type::Vec3) && xyz) ||
                    ((base == Type::Vec4 || base == Type::Quat) && xyzw);
                if (!valid) {
                    AddDiagnostic(expression.location, "DSL314",
                        "Type '" + std::string(TypeName(base)) +
                            "' has no field '" + expression.value + "'.");
                    return Type::Invalid;
                }
                expression.type = Type::F32;
                return expression.type;
            }

            static std::string CallableName(const Expression& expression)
            {
                if (expression.kind == ExpressionKind::Name) {
                    return expression.value;
                }
                if (expression.kind == ExpressionKind::Member &&
                    !expression.operands.empty()) {
                    const std::string prefix =
                        CallableName(expression.operands.front());
                    return prefix.empty() ? std::string{} :
                        prefix + "." + expression.value;
                }
                return {};
            }

            Type CheckCall(Expression& expression)
            {
                if (expression.operands.empty()) {
                    return Type::Invalid;
                }
                const std::string name =
                    CallableName(expression.operands.front());
                if (name.empty()) {
                    AddDiagnostic(expression.location, "DSL315",
                        "Only statically named functions may be called.");
                    return Type::Invalid;
                }

                const bool has_stratium_prefix =
                    name.starts_with("stratium.");
                const std::string canonical_name = has_stratium_prefix
                    ? name.substr(std::string_view{"stratium."}.size())
                    : name;

                const std::size_t argument_count =
                    expression.operands.size() - 1;
                const FunctionSignature* signature = nullptr;
                std::vector<Type> checked_argument_types;
                if (const auto builtin = signatures_.find(canonical_name);
                    builtin != signatures_.end()) {
                    const auto separator = canonical_name.find('.');
                    const std::string module_name =
                        separator == std::string::npos
                            ? std::string{}
                            : canonical_name.substr(0, separator);
                    if (has_stratium_prefix && !stratium_imported_) {
                        AddDiagnostic(expression.location, "DSL324",
                            "Module 'stratium' is not imported. Add 'import stratium;' for qualified access.");
                        return Type::Invalid;
                    }
                    if (!has_stratium_prefix &&
                        !imported_modules_.contains(module_name)) {
                        if (stratium_imported_) {
                            AddDiagnostic(expression.location, "DSL324",
                                "Module '" + module_name +
                                    "' is not imported. Use 'stratium." +
                                    canonical_name +
                                    "' or add 'import stratium." +
                                    module_name + ";'.");
                        } else {
                            AddDiagnostic(expression.location, "DSL324",
                                "Module '" + module_name +
                                    "' is not imported. Add 'import stratium." +
                                    module_name + ";' or 'import stratium;'.");
                        }
                        return Type::Invalid;
                    }
                    std::vector<const FunctionSignature*> matching_arities;
                    for (const auto& candidate : builtin->second) {
                        if (candidate.parameters.size() == argument_count) {
                            matching_arities.push_back(&candidate);
                        }
                    }
                    if (matching_arities.empty()) {
                        signature = &builtin->second.front();
                    } else if (matching_arities.size() == 1) {
                        signature = matching_arities.front();
                    } else {
                        checked_argument_types.reserve(argument_count);
                        for (std::size_t index = 1;
                             index < expression.operands.size(); ++index) {
                            checked_argument_types.push_back(
                                CheckExpression(expression.operands[index]));
                        }
                        for (const auto* candidate : matching_arities) {
                            if (candidate->parameters == checked_argument_types) {
                                signature = candidate;
                                break;
                            }
                        }
                        if (signature == nullptr) {
                            AddDiagnostic(expression.location, "DSL322",
                                "No overload of '" + name +
                                    "' matches the argument types.");
                            return Type::Invalid;
                        }
                    }
                } else if (const auto user = user_signatures_.find(name);
                    user != user_signatures_.end()) {
                    signature = &user->second;
                }

                if (signature == nullptr) {
                    AddDiagnostic(expression.location, "DSL316",
                        "Unknown function '" + name + "'.");
                    for (std::size_t index = 1;
                         index < expression.operands.size(); ++index) {
                        CheckExpression(expression.operands[index]);
                    }
                    return Type::Invalid;
                }

                if (argument_count != signature->parameters.size()) {
                    AddDiagnostic(expression.location, "DSL317",
                        "Function '" + name + "' expects " +
                            std::to_string(signature->parameters.size()) +
                            " argument(s), received " +
                            std::to_string(argument_count) + ".");
                    if (checked_argument_types.empty()) {
                        for (std::size_t index = 1;
                             index < expression.operands.size(); ++index) {
                            CheckExpression(expression.operands[index]);
                        }
                    }
                    return Type::Invalid;
                }

                for (std::size_t index = 0; index < argument_count; ++index) {
                    Expression& argument = expression.operands[index + 1];
                    const Type expected = signature->parameters[index];
                    const Type actual = checked_argument_types.empty()
                        ? CheckExpression(argument, expected)
                        : checked_argument_types[index];
                    if (actual != Type::Invalid && actual != expected) {
                        AddTypeMismatch(argument.location, expected, actual);
                    }
                }
                expression.type = signature->result;
                return expression.type;
            }

            Type CheckUnary(Expression& expression)
            {
                if (expression.operands.empty()) {
                    return Type::Invalid;
                }
                Expression& operand = expression.operands.front();
                if (expression.value == "-" &&
                    operand.kind == ExpressionKind::Literal &&
                    operand.literal_kind == LiteralKind::Integer) {
                    std::uint64_t value = 0;
                    const auto parsed = std::from_chars(
                        operand.value.data(),
                        operand.value.data() + operand.value.size(), value);
                    if (parsed.ec == std::errc{} &&
                        parsed.ptr == operand.value.data() +
                            operand.value.size() &&
                        value == static_cast<std::uint64_t>(
                            std::numeric_limits<std::int32_t>::max()) + 1) {
                        operand.type = Type::I32;
                        expression.type = Type::I32;
                        return expression.type;
                    }
                }

                const Type operand_type = CheckExpression(operand);
                if (expression.value == "!" && operand_type == Type::Bool) {
                    expression.type = Type::Bool;
                } else if (expression.value == "-" &&
                    (operand_type == Type::I32 || IsFloat(operand_type))) {
                    expression.type = operand_type;
                } else {
                    AddDiagnostic(expression.location, "DSL318",
                        "Unary operator '" + expression.value +
                            "' is not defined for type '" +
                            TypeName(operand_type) + "'.");
                }
                return expression.type;
            }

            Type CheckBinary(Expression& expression)
            {
                if (expression.operands.size() != 2) {
                    return Type::Invalid;
                }
                Expression& left = expression.operands[0];
                Expression& right = expression.operands[1];
                const std::string& operation = expression.value;
                const bool left_is_numeric_literal =
                    left.kind == ExpressionKind::Literal &&
                    (left.literal_kind == LiteralKind::Integer ||
                        left.literal_kind == LiteralKind::Float);
                const bool right_is_numeric_literal =
                    right.kind == ExpressionKind::Literal &&
                    (right.literal_kind == LiteralKind::Integer ||
                        right.literal_kind == LiteralKind::Float);
                Type left_type = Type::Invalid;
                Type right_type = Type::Invalid;
                if (left_is_numeric_literal && !right_is_numeric_literal) {
                    right_type = CheckExpression(right);
                    left_type = CheckExpression(left, right_type);
                } else {
                    left_type = CheckExpression(left);
                    right_type = CheckExpression(right,
                        left_type == Type::Invalid
                            ? std::nullopt
                            : std::optional<Type>{left_type});
                }
                if (left_type == Type::Invalid ||
                    right_type == Type::Invalid) {
                    return Type::Invalid;
                }
                if (left_type != right_type) {
                    AddTypeMismatch(right.location, left_type, right_type);
                    return Type::Invalid;
                }

                if (operation == "&&" || operation == "||") {
                    if (left_type != Type::Bool) {
                        AddDiagnostic(expression.location, "DSL319",
                            "Boolean operators require bool operands.");
                        return Type::Invalid;
                    }
                    expression.type = Type::Bool;
                    return expression.type;
                }
                if (operation == "==" || operation == "!=") {
                    if (!IsComparable(left_type)) {
                        AddDiagnostic(expression.location, "DSL319",
                            "Values of this type cannot be compared.");
                        return Type::Invalid;
                    }
                    expression.type = Type::Bool;
                    return expression.type;
                }
                if (operation == "<" || operation == "<=" ||
                    operation == ">" || operation == ">=") {
                    if (!IsNumeric(left_type)) {
                        AddDiagnostic(expression.location, "DSL319",
                            "Ordered comparisons require numeric operands.");
                        return Type::Invalid;
                    }
                    expression.type = Type::Bool;
                    return expression.type;
                }
                if (!IsNumeric(left_type) ||
                    (operation == "%" && !IsInteger(left_type))) {
                    AddDiagnostic(expression.location, "DSL319",
                        "Arithmetic operator '" + operation +
                            "' is not defined for type '" +
                            TypeName(left_type) + "'.");
                    return Type::Invalid;
                }
                expression.type = left_type;
                return expression.type;
            }

            Type CheckCast(Expression& expression)
            {
                if (expression.operands.empty()) {
                    return Type::Invalid;
                }
                const Type source = CheckExpression(expression.operands.front());
                if (!IsNumeric(source) || !IsNumeric(expression.cast_type)) {
                    AddDiagnostic(expression.location, "DSL320",
                        "Explicit casts are supported only between numeric types.");
                    return Type::Invalid;
                }
                expression.type = expression.cast_type;
                return expression.type;
            }

            const Binding* FindBinding(std::string_view name) const noexcept
            {
                for (auto scope = scopes_.rbegin();
                     scope != scopes_.rend(); ++scope) {
                    const auto binding = scope->find(std::string(name));
                    if (binding != scope->end()) {
                        return &binding->second;
                    }
                }
                return nullptr;
            }

            void AddTypeMismatch(
                const SourceLocation& location,
                Type expected,
                Type actual)
            {
                AddDiagnostic(location, "DSL321",
                    std::string{"Expected type '"} + TypeName(expected) +
                        "', received '" + TypeName(actual) + "'.");
            }

            TypedProgram program_;
            SignatureTable signatures_;
            bool stratium_imported_ = false;
            std::unordered_set<std::string> imported_modules_;
            std::unordered_map<std::string, FunctionSignature> user_signatures_;
            std::vector<std::unordered_map<std::string, Binding>> scopes_;
            std::vector<Diagnostic> diagnostics_;
        };

    } // namespace

    TypeCheckResult CheckTypes(TypedProgram program)
    {
        return TypeChecker(std::move(program)).Run();
    }

} // namespace Stratium::DSL::Detail
