#include "LuaSourceGenerator.hpp"

#include <cstdint>
#include <charconv>
#include <string>
#include <string_view>
#include <utility>

namespace Stratium::DSL::Detail {
    namespace {

        std::string EscapeLuaString(std::string_view value)
        {
            std::string escaped{"\""};
            for (const unsigned char character : value) {
                if (character == '"' || character == '\\') {
                    escaped.push_back('\\');
                    escaped.push_back(static_cast<char>(character));
                } else if (character < 0x20 || character == 0x7f) {
                    escaped.push_back('\\');
                    escaped.push_back(
                        static_cast<char>('0' + (character / 100) % 10));
                    escaped.push_back(
                        static_cast<char>('0' + (character / 10) % 10));
                    escaped.push_back(
                        static_cast<char>('0' + character % 10));
                } else {
                    escaped.push_back(static_cast<char>(character));
                }
            }
            escaped.push_back('"');
            return escaped;
        }

        std::string CapabilityName(std::string_view name)
        {
            std::string_view canonical = name;
            if (canonical.starts_with("stratium.")) {
                canonical.remove_prefix(std::string_view{"stratium."}.size());
            }
            constexpr std::string_view capabilities[] = {
                "runtime.quit",
                "math.vec2", "math.vec3", "math.vec4", "math.quat",
                "math.length",
                "entity.create", "entity.destroy", "entity.is_alive",
                "input.is_key_down", "input.was_key_pressed",
                "transform.get_position", "transform.set_position",
                "transform.translate"};
            for (const auto capability : capabilities) {
                if (canonical == capability) {
                    return "__stratium_dsl_api." + std::string{canonical};
                }
            }
            return std::string{name};
        }

        std::string ExpressionSource(const Expression& expression)
        {
            switch (expression.kind) {
            case ExpressionKind::Literal:
                switch (expression.literal_kind) {
                case LiteralKind::Boolean:
                    return expression.value;
                case LiteralKind::Integer:
                    if (expression.type == Type::F32) {
                        return "__stratium_dsl_cast(\"f32\", " +
                            expression.value + ")";
                    }
                    return expression.value;
                case LiteralKind::Float:
                    if (expression.type == Type::F32) {
                        return "__stratium_dsl_cast(\"f32\", " +
                            expression.value + ")";
                    }
                    return expression.value;
                case LiteralKind::String:
                    return EscapeLuaString(expression.value);
                }
                break;
            case ExpressionKind::Name:
                return expression.value;
            case ExpressionKind::Member:
                if (!expression.operands.empty()) {
                    return ExpressionSource(expression.operands.front()) +
                        "." + expression.value;
                }
                break;
            case ExpressionKind::Call:
                if (!expression.operands.empty()) {
                    std::string result = CapabilityName(
                        [&expression] {
                            std::string name;
                            const auto append_name = [&name](
                                                        const auto& self,
                                                        const Expression& part) -> void {
                                if (part.kind == ExpressionKind::Name) {
                                    name = part.value;
                                } else if (part.kind == ExpressionKind::Member &&
                                           !part.operands.empty()) {
                                    self(self, part.operands.front());
                                    if (!name.empty()) {
                                        name += ".";
                                    }
                                    name += part.value;
                                }
                            };
                            append_name(append_name,
                                expression.operands.front());
                            return name;
                        }());
                    result += "(";
                    for (std::size_t index = 1;
                         index < expression.operands.size(); ++index) {
                        if (index > 1) {
                            result += ", ";
                        }
                        result += ExpressionSource(expression.operands[index]);
                    }
                    result += ")";
                    return result;
                }
                break;
            case ExpressionKind::Unary:
                if (!expression.operands.empty()) {
                    const auto& operand = expression.operands.front();
                    if (expression.value == "!") {
                        return "(not " + ExpressionSource(operand) + ")";
                    }
                    if (expression.type == Type::I32 &&
                        operand.kind == ExpressionKind::Literal &&
                        operand.literal_kind == LiteralKind::Integer &&
                        operand.value == "2147483648") {
                        return "-2147483648";
                    }
                    return "__stratium_dsl_negate(" +
                        EscapeLuaString(TypeName(expression.type)) + ", " +
                        ExpressionSource(operand) + ")";
                }
                break;
            case ExpressionKind::Binary:
                if (expression.operands.size() == 2) {
                    const auto& left = expression.operands[0];
                    const auto& right = expression.operands[1];
                    const auto left_source = ExpressionSource(left);
                    const auto right_source = ExpressionSource(right);
                    if (expression.value == "&&" || expression.value == "||") {
                        return "(" + left_source +
                            (expression.value == "&&" ? " and " : " or ") +
                            right_source + ")";
                    }
                    if (expression.value == "==" || expression.value == "!=" ||
                        expression.value == "<" || expression.value == "<=" ||
                        expression.value == ">" || expression.value == ">=") {
                        return "(" + left_source + " " +
                            (expression.value == "!=" ? "~=" : expression.value) +
                            " " + right_source + ")";
                    }
                    if (expression.type == Type::I32 ||
                        expression.type == Type::U32) {
                        return "__stratium_dsl_integer(" +
                            EscapeLuaString(TypeName(expression.type)) + ", " +
                            EscapeLuaString(expression.value) + ", " +
                            left_source + ", " + right_source + ")";
                    }
                    return "__stratium_dsl_float(" +
                        EscapeLuaString(TypeName(expression.type)) + ", " +
                        EscapeLuaString(expression.value) + ", " +
                        left_source + ", " + right_source + ")";
                }
                break;
            case ExpressionKind::Cast:
                if (!expression.operands.empty()) {
                    return "__stratium_dsl_cast(" +
                        EscapeLuaString(TypeName(expression.cast_type)) + ", " +
                        ExpressionSource(expression.operands.front()) + ")";
                }
                break;
            }
            return "nil";
        }

        class Generator
        {
        public:
            GeneratedProgram Generate(const TypedProgram& program)
            {
                SourceLocation first_location;
                if (!program.imports.empty()) {
                    first_location = program.imports.front().location;
                } else if (!program.functions.empty()) {
                    first_location = program.functions.front().location;
                } else if (!program.components.empty()) {
                    first_location = program.components.front().location;
                }
                EmitLine("local __stratium_dsl_api = __stratium_dsl_api",
                    first_location);

                for (const auto& import_decl : program.imports) {
                    std::string path;
                    for (std::size_t index = 0;
                         index < import_decl.path.size(); ++index) {
                        if (index > 0) {
                            path.push_back('.');
                        }
                        path += import_decl.path[index];
                    }
                    EmitLine("-- import " + path, import_decl.location);
                }
                for (const auto& component : program.components) {
                    EmitLine("-- component " + component.name +
                        " (compile-time schema)", component.location);
                }
                for (const auto& function : program.functions) {
                    EmitFunction(function);
                }
                return {std::move(source_), std::move(source_map_)};
            }

        private:
            void EmitLine(std::string line, const SourceLocation& location)
            {
                source_.append(indent_ * 4, ' ');
                source_ += line;
                source_.push_back('\n');
                source_map_.push_back({next_line_++, location});
            }

            void EmitFunction(const FunctionDeclaration& function)
            {
                std::string signature = "function " + function.name + "(";
                for (std::size_t index = 0;
                     index < function.parameters.size(); ++index) {
                    if (index > 0) {
                        signature += ", ";
                    }
                    signature += function.parameters[index].name;
                }
                signature += ")";
                EmitLine(std::move(signature), function.location);
                ++indent_;
                EmitStatements(function.body);
                --indent_;
                EmitLine("end", function.location);
            }

            void EmitStatements(const std::vector<Statement>& statements)
            {
                for (const auto& statement : statements) {
                    switch (statement.kind) {
                    case StatementKind::Local:
                        EmitLine("local " + statement.name + " = " +
                            ExpressionSource(statement.expression),
                            statement.location);
                        break;
                    case StatementKind::Assignment:
                        EmitLine(ExpressionSource(statement.target) + " = " +
                            ExpressionSource(statement.expression),
                            statement.location);
                        break;
                    case StatementKind::Expression:
                        EmitLine(ExpressionSource(statement.expression),
                            statement.location);
                        break;
                    case StatementKind::Return:
                        EmitLine(statement.has_expression
                                ? "return " +
                                    ExpressionSource(statement.expression)
                                : "return",
                            statement.location);
                        break;
                    case StatementKind::If:
                        EmitLine("if " +
                            ExpressionSource(statement.expression) + " then",
                            statement.location);
                        ++indent_;
                        EmitStatements(statement.body);
                        --indent_;
                        if (!statement.alternative.empty()) {
                            EmitLine("else", statement.location);
                            ++indent_;
                            EmitStatements(statement.alternative);
                            --indent_;
                        }
                        EmitLine("end", statement.location);
                        break;
                    case StatementKind::While:
                        EmitLine("while " +
                            ExpressionSource(statement.expression) + " do",
                            statement.location);
                        ++indent_;
                        EmitStatements(statement.body);
                        --indent_;
                        EmitLine("end", statement.location);
                        break;
                    }
                }
            }

            std::string source_;
            std::vector<SourceMapEntry> source_map_;
            std::size_t next_line_ = 1;
            std::size_t indent_ = 0;
        };

    } // namespace

    GeneratedProgram GenerateLuaSource(const TypedProgram& program)
    {
        return Generator{}.Generate(program);
    }

} // namespace Stratium::DSL::Detail

namespace Stratium::DSL {
    namespace {

        int HexDigit(char character)
        {
            if (character >= '0' && character <= '9') {
                return character - '0';
            }
            if (character >= 'A' && character <= 'F') {
                return character - 'A' + 10;
            }
            if (character >= 'a' && character <= 'f') {
                return character - 'a' + 10;
            }
            return -1;
        }

        bool DecodeSourceName(
            std::string_view encoded, std::string& decoded)
        {
            decoded.clear();
            for (std::size_t index = 0; index < encoded.size(); ++index) {
                if (encoded[index] != '%') {
                    decoded.push_back(encoded[index]);
                    continue;
                }
                if (index + 2 >= encoded.size()) {
                    return false;
                }
                const int high = HexDigit(encoded[index + 1]);
                const int low = HexDigit(encoded[index + 2]);
                if (high < 0 || low < 0) {
                    return false;
                }
                decoded.push_back(static_cast<char>((high << 4) | low));
                index += 2;
            }
            return true;
        }

        bool ParsePositiveInteger(std::string_view text, std::size_t& value)
        {
            if (text.empty()) {
                return false;
            }
            const auto result = std::from_chars(
                text.data(), text.data() + text.size(), value);
            return result.ec == std::errc{} &&
                result.ptr == text.data() + text.size() && value > 0;
        }

        void AppendPercentEncoded(std::string& output, std::string_view input)
        {
            constexpr char hex[] = "0123456789ABCDEF";
            for (const unsigned char character : input) {
                const bool unreserved =
                    (character >= 'a' && character <= 'z') ||
                    (character >= 'A' && character <= 'Z') ||
                    (character >= '0' && character <= '9') ||
                    character == '-' || character == '_' ||
                    character == '.' || character == '~';
                if (unreserved) {
                    output.push_back(static_cast<char>(character));
                } else {
                    output.push_back('%');
                    output.push_back(hex[character >> 4]);
                    output.push_back(hex[character & 0x0f]);
                }
            }
        }

    } // namespace

    std::string GeneratedProgram::SerializeSourceMap() const
    {
        std::string result{"stratium-dsl-map-v1\n"};
        for (const auto& entry : source_map) {
            result += std::to_string(entry.generated_line);
            result.push_back('\t');
            AppendPercentEncoded(result, entry.source.source);
            result.push_back('\t');
            result += std::to_string(entry.source.line);
            result.push_back('\t');
            result += std::to_string(entry.source.column);
            result.push_back('\n');
        }
        return result;
    }

    std::optional<SourceLocation> GeneratedProgram::MapGeneratedLine(
        std::size_t line) const
    {
        for (const auto& entry : source_map) {
            if (entry.generated_line == line) {
                return entry.source;
            }
        }
        return std::nullopt;
    }

    bool ParseSourceMap(
        std::string_view serialized, std::vector<SourceMapEntry>& entries,
        std::string& error)
    {
        constexpr std::string_view header{"stratium-dsl-map-v1\n"};
        if (!serialized.starts_with(header)) {
            error = "DSL source map has an unsupported or missing version header.";
            return false;
        }

        std::vector<SourceMapEntry> parsed_entries;
        std::size_t offset = header.size();
        while (offset < serialized.size()) {
            const auto line_end = serialized.find('\n', offset);
            const auto end = line_end == std::string_view::npos
                ? serialized.size() : line_end;
            const auto line = serialized.substr(offset, end - offset);
            offset = line_end == std::string_view::npos
                ? serialized.size() : line_end + 1;
            if (line.empty()) {
                error = "DSL source map contains an empty entry.";
                return false;
            }

            std::string_view fields[4];
            std::size_t field_start = 0;
            for (std::size_t field_index = 0; field_index < 3; ++field_index) {
                const auto separator = line.find('\t', field_start);
                if (separator == std::string_view::npos) {
                    error = "DSL source map entry has an invalid field count.";
                    return false;
                }
                fields[field_index] = line.substr(
                    field_start, separator - field_start);
                field_start = separator + 1;
            }
            if (line.find('\t', field_start) != std::string_view::npos) {
                error = "DSL source map entry has an invalid field count.";
                return false;
            }
            fields[3] = line.substr(field_start);

            SourceMapEntry entry;
            if (!ParsePositiveInteger(fields[0], entry.generated_line) ||
                !DecodeSourceName(fields[1], entry.source.source) ||
                entry.source.source.empty() ||
                !ParsePositiveInteger(fields[2], entry.source.line) ||
                !ParsePositiveInteger(fields[3], entry.source.column) ||
                (!parsed_entries.empty() &&
                 entry.generated_line <= parsed_entries.back().generated_line)) {
                error = "DSL source map entry contains invalid location data.";
                return false;
            }
            parsed_entries.push_back(std::move(entry));
        }

        entries = std::move(parsed_entries);
        error.clear();
        return true;
    }

} // namespace Stratium::DSL
