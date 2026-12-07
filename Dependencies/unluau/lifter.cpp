#include "lifter.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <locale>
#include <set>
#include <sstream>
#include <unordered_set>

namespace unluau_native
{
    namespace
    {
        std::string format_double_value(double value)
        {
            if (std::isinf(value))
                return value > 0 ? "∞" : "-∞";
            if (std::isnan(value))
                return "nan";

            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << value;
            std::string text = stream.str();
            std::replace(text.begin(), text.end(), 'e', 'E');
            return text;
        }

        std::string format_float_component(float value)
        {
            constexpr float epsilon = 0.000001f;
            if (std::fabs(value) <= epsilon)
                return "0";

            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::setprecision(9) << value;
            return stream.str();
        }

        bool is_zero(float value)
        {
            constexpr float epsilon = 0.000001f;
            return std::fabs(value) <= epsilon;
        }

        std::string vector_to_string(const std::vector<float>& values)
        {
            if (values.empty())
                return "Vector3.zero";

            const float x = values.size() > 0 ? values[0] : 0.0f;
            const float y = values.size() > 1 ? values[1] : 0.0f;
            const float z = values.size() > 2 ? values[2] : 0.0f;
            const float w = values.size() > 3 ? values[3] : 0.0f;

            if (values.size() >= 3 && is_zero(w)) {
                if (is_zero(x) && is_zero(y) && is_zero(z))
                    return "Vector3.zero";

                std::ostringstream stream;
                stream.imbue(std::locale::classic());
                stream << "Vector3.new(" << format_float_component(x) << ", " << format_float_component(y) << ", "
                       << format_float_component(z) << ")";
                return stream.str();
            }

            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << "vector.create(";
            for (std::size_t i = 0; i < values.size(); ++i) {
                if (i != 0)
                    stream << ", ";
                stream << format_float_component(values[i]);
            }
            stream << ")";
            return stream.str();
        }

        bool is_function_statement(const std::shared_ptr<Statement>& statement)
        {
            if (auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(statement))
                return std::dynamic_pointer_cast<Closure>(local_assignment->value) != nullptr;

            if (auto assignment = std::dynamic_pointer_cast<Assignment>(statement))
                return std::dynamic_pointer_cast<Closure>(assignment->value) != nullptr;

            return false;
        }

        std::string escape_string(std::string value)
        {
            auto replace_all = [](std::string& target, const std::string& from, const std::string& to) {
                if (from.empty())
                    return;

                std::size_t pos = 0;
                while ((pos = target.find(from, pos)) != std::string::npos) {
                    target.replace(pos, from.size(), to);
                    pos += to.size();
                }
            };

            replace_all(value, "\n", "\\n");
            replace_all(value, "\a", "\\a");
            replace_all(value, "\b", "\\b");
            replace_all(value, "\f", "\\f");
            replace_all(value, "\r", "\\r");
            replace_all(value, "\t", "\\t");
            replace_all(value, "\v", "\\v");
            replace_all(value, "\"", "\\\"");
            replace_all(value, "\'", "\\'");
            return value;
        }

        std::vector<std::string> concat_names(const std::vector<std::string>& left, const std::vector<std::string>& right)
        {
            if (left.empty())
                return right;
            if (right.empty())
                return left;

            std::vector<std::string> result = left;
            result.insert(result.end(), right.begin(), right.end());
            return result;
        }

        std::string join_names(const std::vector<std::string>& names)
        {
            std::ostringstream stream;
            for (std::size_t i = 0; i < names.size(); ++i) {
                if (i != 0)
                    stream << ".";
                stream << names[i];
            }
            return stream.str();
        }

        bool expression_uses_decleration(const std::shared_ptr<Expression>& expression, const std::shared_ptr<Decleration>& decleration)
        {
            if (!expression || !decleration)
                return false;

            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression)) {
                if (local->decleration && local->decleration->reg == decleration->reg && local->decleration->type == decleration->type)
                    return true;
                return expression_uses_decleration(local->expression, decleration);
            }

            if (auto group = std::dynamic_pointer_cast<ExpressionGroup>(expression))
                return expression_uses_decleration(group->expression, decleration);

            if (auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression))
                return expression_uses_decleration(unary->expression, decleration);

            if (auto binary = std::dynamic_pointer_cast<BinaryExpression>(expression))
                return expression_uses_decleration(binary->left, decleration)
                    || expression_uses_decleration(binary->right, decleration);

            if (auto name_index = std::dynamic_pointer_cast<NameIndex>(expression))
                return expression_uses_decleration(name_index->expression, decleration);

            if (auto expression_index = std::dynamic_pointer_cast<ExpressionIndex>(expression))
                return expression_uses_decleration(expression_index->expression, decleration)
                    || expression_uses_decleration(expression_index->index, decleration);

            if (auto list = std::dynamic_pointer_cast<ExpressionList>(expression)) {
                for (const auto& item : list->expressions) {
                    if (expression_uses_decleration(item, decleration))
                        return true;
                }
                return false;
            }

            if (auto call = std::dynamic_pointer_cast<FunctionCall>(expression)) {
                if (expression_uses_decleration(call->function, decleration))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (expression_uses_decleration(argument, decleration))
                        return true;
                }
                return false;
            }

            if (auto interpolated = std::dynamic_pointer_cast<InterpolatedStringLiteral>(expression)) {
                for (const auto& argument : interpolated->arguments) {
                    if (expression_uses_decleration(argument, decleration))
                        return true;
                }
                return false;
            }

            if (auto table = std::dynamic_pointer_cast<TableLiteral>(expression)) {
                for (const auto& entry : table->entries) {
                    if (expression_uses_decleration(entry.key, decleration) || expression_uses_decleration(entry.value, decleration))
                        return true;
                }
                return false;
            }

            if (auto builtin = std::dynamic_pointer_cast<Builtin>(expression))
                return expression_uses_decleration(builtin->expression, decleration);

            return false;
        }

        bool expression_contains_call_using_decleration(const std::shared_ptr<Expression>& expression,
                                                        const std::shared_ptr<Decleration>& decleration)
        {
            if (!expression || !decleration)
                return false;

            if (auto call = std::dynamic_pointer_cast<FunctionCall>(expression)) {
                if (expression_uses_decleration(call->function, decleration))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (expression_uses_decleration(argument, decleration))
                        return true;
                }
                if (expression_contains_call_using_decleration(call->function, decleration))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (expression_contains_call_using_decleration(argument, decleration))
                        return true;
                }
                return false;
            }

            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression))
                return expression_contains_call_using_decleration(local->expression, decleration);

            if (auto group = std::dynamic_pointer_cast<ExpressionGroup>(expression))
                return expression_contains_call_using_decleration(group->expression, decleration);

            if (auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression))
                return expression_contains_call_using_decleration(unary->expression, decleration);

            if (auto binary = std::dynamic_pointer_cast<BinaryExpression>(expression))
                return expression_contains_call_using_decleration(binary->left, decleration)
                    || expression_contains_call_using_decleration(binary->right, decleration);

            if (auto name_index = std::dynamic_pointer_cast<NameIndex>(expression))
                return expression_contains_call_using_decleration(name_index->expression, decleration);

            if (auto expression_index = std::dynamic_pointer_cast<ExpressionIndex>(expression))
                return expression_contains_call_using_decleration(expression_index->expression, decleration)
                    || expression_contains_call_using_decleration(expression_index->index, decleration);

            if (auto list = std::dynamic_pointer_cast<ExpressionList>(expression)) {
                for (const auto& item : list->expressions) {
                    if (expression_contains_call_using_decleration(item, decleration))
                        return true;
                }
                return false;
            }

            if (auto interpolated = std::dynamic_pointer_cast<InterpolatedStringLiteral>(expression)) {
                for (const auto& argument : interpolated->arguments) {
                    if (expression_contains_call_using_decleration(argument, decleration))
                        return true;
                }
                return false;
            }

            if (auto table = std::dynamic_pointer_cast<TableLiteral>(expression)) {
                for (const auto& entry : table->entries) {
                    if (expression_contains_call_using_decleration(entry.key, decleration)
                        || expression_contains_call_using_decleration(entry.value, decleration)) {
                        return true;
                    }
                }
                return false;
            }

            if (auto builtin = std::dynamic_pointer_cast<Builtin>(expression))
                return expression_contains_call_using_decleration(builtin->expression, decleration);

            return false;
        }

        bool statement_contains_call_using_decleration(const std::shared_ptr<Statement>& statement,
                                                       const std::shared_ptr<Decleration>& decleration)
        {
            if (!statement || !decleration)
                return false;

            if (auto statement_expression = std::dynamic_pointer_cast<StatementExpression>(statement))
                return expression_contains_call_using_decleration(statement_expression->expression, decleration);

            if (auto assignment = std::dynamic_pointer_cast<Assignment>(statement))
                return expression_contains_call_using_decleration(assignment->variable, decleration)
                    || expression_contains_call_using_decleration(assignment->value, decleration);

            if (auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(statement))
                return expression_contains_call_using_decleration(local_assignment->expression, decleration)
                    || expression_contains_call_using_decleration(local_assignment->value, decleration);

            if (auto return_statement = std::dynamic_pointer_cast<Return>(statement)) {
                for (const auto& expression : return_statement->expressions) {
                    if (expression_contains_call_using_decleration(expression, decleration))
                        return true;
                }
                return false;
            }

            if (auto block = std::dynamic_pointer_cast<Block>(statement)) {
                for (const auto& child : block->statements) {
                    if (statement_contains_call_using_decleration(child, decleration))
                        return true;
                }
                return false;
            }

            if (auto if_else = std::dynamic_pointer_cast<IfElse>(statement)) {
                return expression_contains_call_using_decleration(if_else->condition, decleration)
                    || statement_contains_call_using_decleration(if_else->if_body, decleration)
                    || statement_contains_call_using_decleration(if_else->else_body, decleration);
            }

            if (auto while_loop = std::dynamic_pointer_cast<WhileLoop>(statement))
                return expression_contains_call_using_decleration(while_loop->condition, decleration)
                    || statement_contains_call_using_decleration(while_loop->body, decleration);

            if (auto repeat_until = std::dynamic_pointer_cast<RepeatUntil>(statement))
                return expression_contains_call_using_decleration(repeat_until->condition, decleration)
                    || statement_contains_call_using_decleration(repeat_until->body, decleration);

            if (auto for_numeric = std::dynamic_pointer_cast<ForLoopNumeric>(statement))
                return statement_contains_call_using_decleration(for_numeric->variable, decleration)
                    || expression_contains_call_using_decleration(for_numeric->limit, decleration)
                    || expression_contains_call_using_decleration(for_numeric->step, decleration)
                    || statement_contains_call_using_decleration(for_numeric->body, decleration);

            if (auto for_generic = std::dynamic_pointer_cast<ForLoopGeneric>(statement))
                return expression_contains_call_using_decleration(for_generic->values, decleration)
                    || statement_contains_call_using_decleration(for_generic->body, decleration);

            return false;
        }

        std::string builtin_name(BuiltinFunction function)
        {
            static const char* k_names[] = {
                "NONE",
                "ASSERT",
                "MATH_ABS", "MATH_ACOS", "MATH_ASIN", "MATH_ATAN2", "MATH_ATAN", "MATH_CEIL", "MATH_COSH", "MATH_COS", "MATH_DEG", "MATH_EXP",
                "MATH_FLOOR", "MATH_FMOD", "MATH_FREXP", "MATH_LDEXP", "MATH_LOG10", "MATH_LOG", "MATH_MAX", "MATH_MIN", "MATH_MODF", "MATH_POW",
                "MATH_RAD", "MATH_SINH", "MATH_SIN", "MATH_SQRT", "MATH_TANH", "MATH_TAN",
                "BIT32_ARSHIFT", "BIT32_BAND", "BIT32_BNOT", "BIT32_BOR", "BIT32_BXOR", "BIT32_BTEST", "BIT32_EXTRACT", "BIT32_LROTATE",
                "BIT32_LSHIFT", "BIT32_REPLACE", "BIT32_RROTATE", "BIT32_RSHIFT",
                "TYPE", "STRING_BYTE", "STRING_CHAR", "STRING_LEN", "TYPEOF", "STRING_SUB", "MATH_CLAMP", "MATH_SIGN", "MATH_ROUND", "RAWSET",
                "RAWGET", "RAWEQUAL", "TABLE_INSERT", "TABLE_UNPACK", "VECTOR", "BIT32_COUNTLZ", "BIT32_COUNTRZ", "SELECT_VARARG", "RAWLEN",
                "BIT32_EXTRACTK", "GETMETATABLE", "SETMETATABLE", "TONUMBER", "TOSTRING", "BIT32_BYTESWAP",
                "BUFFER_READI8", "BUFFER_READU8", "BUFFER_WRITEU8", "BUFFER_READI16", "BUFFER_READU16", "BUFFER_WRITEU16", "BUFFER_READI32",
                "BUFFER_READU32", "BUFFER_WRITEU32", "BUFFER_READF32", "BUFFER_WRITEF32", "BUFFER_READF64", "BUFFER_WRITEF64",
            };

            const auto index = static_cast<std::size_t>(function);
            if (index >= std::size(k_names))
                throw DecompilerException(Stage::Lifter, "unexpected builtin id");

            return k_names[index];
        }

        std::string to_lower_ascii(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
                return static_cast<char>(std::tolower(ch));
            });
            return value;
        }

        std::vector<std::string> split_string(const std::string& value, char delimiter)
        {
            std::vector<std::string> parts;
            std::string current;

            for (char ch : value) {
                if (ch == delimiter) {
                    parts.push_back(current);
                    current.clear();
                } else {
                    current.push_back(ch);
                }
            }

            parts.push_back(current);
            return parts;
        }

        std::string render_statement(const std::shared_ptr<Statement>& statement)
        {
            if (!statement)
                return {};

            std::ostringstream stream;
            Output output(stream);
            statement->write(output);
            output.flush();
            return stream.str();
        }

        bool names_intersect(const std::vector<std::string>& expression_names, const std::unordered_set<std::string>& names)
        {
            for (const auto& name : expression_names) {
                if (!name.empty() && names.contains(name))
                    return true;
            }
            return false;
        }

        std::vector<std::string> get_assignment_target_names(const std::shared_ptr<Expression>& expression)
        {
            if (!expression)
                return {};

            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression))
                return { local->decleration ? local->decleration->name() : std::string{} };

            return expression->get_names();
        }

        bool is_dereference_expression(const std::shared_ptr<Expression>& expression)
        {
            return std::dynamic_pointer_cast<NameIndex>(expression) != nullptr
                || std::dynamic_pointer_cast<ExpressionIndex>(expression) != nullptr;
        }

        bool uses_dereference(const std::string& body_text, const std::string& root_name)
        {
            return body_text.find(root_name + ".") != std::string::npos
                || body_text.find(root_name + ":") != std::string::npos
                || body_text.find(root_name + "[") != std::string::npos;
        }

        bool contains_dereference_expression(const std::shared_ptr<Expression>& expression,
                                             const std::unordered_set<std::string>& names,
                                             std::unordered_set<const void*>& visited);
        bool contains_dereference_statement(const std::shared_ptr<Statement>& statement,
                                            const std::unordered_set<std::string>& names,
                                            std::unordered_set<const void*>& visited);
        bool contains_assignment_expression(const std::shared_ptr<Expression>& expression,
                                            const std::unordered_set<std::string>& names,
                                            std::unordered_set<const void*>& visited);
        bool contains_assignment_statement(const std::shared_ptr<Statement>& statement,
                                           const std::unordered_set<std::string>& names,
                                           std::unordered_set<const void*>& visited);
        bool contains_method_call_expression(const std::shared_ptr<Expression>& expression,
                                             const std::string& method_name,
                                             std::unordered_set<const void*>& visited);
        bool contains_method_call_statement(const std::shared_ptr<Statement>& statement,
                                            const std::string& method_name,
                                            std::unordered_set<const void*>& visited);

        bool contains_dereference_expression(const std::shared_ptr<Expression>& expression,
                                             const std::unordered_set<std::string>& names,
                                             std::unordered_set<const void*>& visited)
        {
            if (!expression || !visited.insert(expression.get()).second)
                return false;

            if (is_dereference_expression(expression) && names_intersect(expression->get_names(), names))
                return true;

            if (auto group = std::dynamic_pointer_cast<ExpressionGroup>(expression))
                return contains_dereference_expression(group->expression, names, visited);
            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression))
                return contains_dereference_expression(local->expression, names, visited);
            if (auto name_index = std::dynamic_pointer_cast<NameIndex>(expression))
                return contains_dereference_expression(name_index->expression, names, visited);
            if (auto expression_index = std::dynamic_pointer_cast<ExpressionIndex>(expression))
                return contains_dereference_expression(expression_index->expression, names, visited)
                    || contains_dereference_expression(expression_index->index, names, visited);
            if (auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression))
                return contains_dereference_expression(unary->expression, names, visited);
            if (auto binary = std::dynamic_pointer_cast<BinaryExpression>(expression))
                return contains_dereference_expression(binary->left, names, visited)
                    || contains_dereference_expression(binary->right, names, visited);
            if (auto call = std::dynamic_pointer_cast<FunctionCall>(expression)) {
                if (contains_dereference_expression(call->function, names, visited))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (contains_dereference_expression(argument, names, visited))
                        return true;
                }
                return false;
            }
            if (auto interpolated = std::dynamic_pointer_cast<InterpolatedStringLiteral>(expression)) {
                for (const auto& argument : interpolated->arguments) {
                    if (contains_dereference_expression(argument, names, visited))
                        return true;
                }
                return false;
            }
            if (auto table = std::dynamic_pointer_cast<TableLiteral>(expression)) {
                for (const auto& entry : table->entries) {
                    if (contains_dereference_expression(entry.key, names, visited)
                        || contains_dereference_expression(entry.value, names, visited)) {
                        return true;
                    }
                }
                return false;
            }
            if (auto list = std::dynamic_pointer_cast<ExpressionList>(expression)) {
                for (const auto& item : list->expressions) {
                    if (contains_dereference_expression(item, names, visited))
                        return true;
                }
                return false;
            }
            if (auto closure = std::dynamic_pointer_cast<Closure>(expression))
                return contains_dereference_statement(closure->block, names, visited);

            return false;
        }

        bool contains_dereference_statement(const std::shared_ptr<Statement>& statement,
                                            const std::unordered_set<std::string>& names,
                                            std::unordered_set<const void*>& visited)
        {
            if (!statement || !visited.insert(statement.get()).second)
                return false;

            if (auto statement_expression = std::dynamic_pointer_cast<StatementExpression>(statement))
                return contains_dereference_expression(statement_expression->expression, names, visited);
            if (auto assignment = std::dynamic_pointer_cast<Assignment>(statement))
                return contains_dereference_expression(assignment->variable, names, visited)
                    || contains_dereference_expression(assignment->value, names, visited);
            if (auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(statement))
                return contains_dereference_expression(local_assignment->expression, names, visited)
                    || contains_dereference_expression(local_assignment->value, names, visited);
            if (auto return_statement = std::dynamic_pointer_cast<Return>(statement)) {
                for (const auto& expression : return_statement->expressions) {
                    if (contains_dereference_expression(expression, names, visited))
                        return true;
                }
                return false;
            }
            if (auto block = std::dynamic_pointer_cast<Block>(statement)) {
                for (const auto& child : block->statements) {
                    if (contains_dereference_statement(child, names, visited))
                        return true;
                }
                return false;
            }
            if (auto if_else = std::dynamic_pointer_cast<IfElse>(statement))
                return contains_dereference_expression(if_else->condition, names, visited)
                    || contains_dereference_statement(if_else->if_body, names, visited)
                    || contains_dereference_statement(if_else->else_body, names, visited);
            if (auto while_loop = std::dynamic_pointer_cast<WhileLoop>(statement))
                return contains_dereference_expression(while_loop->condition, names, visited)
                    || contains_dereference_statement(while_loop->body, names, visited);
            if (auto repeat_until = std::dynamic_pointer_cast<RepeatUntil>(statement))
                return contains_dereference_expression(repeat_until->condition, names, visited)
                    || contains_dereference_statement(repeat_until->body, names, visited);
            if (auto for_numeric = std::dynamic_pointer_cast<ForLoopNumeric>(statement))
                return contains_dereference_statement(for_numeric->variable, names, visited)
                    || contains_dereference_expression(for_numeric->limit, names, visited)
                    || contains_dereference_expression(for_numeric->step, names, visited)
                    || contains_dereference_statement(for_numeric->body, names, visited);
            if (auto for_generic = std::dynamic_pointer_cast<ForLoopGeneric>(statement))
                return contains_dereference_expression(for_generic->values, names, visited)
                    || contains_dereference_statement(for_generic->body, names, visited);

            return false;
        }

        bool contains_assignment_expression(const std::shared_ptr<Expression>& expression,
                                            const std::unordered_set<std::string>& names,
                                            std::unordered_set<const void*>& visited)
        {
            if (!expression || !visited.insert(expression.get()).second)
                return false;

            if (auto group = std::dynamic_pointer_cast<ExpressionGroup>(expression))
                return contains_assignment_expression(group->expression, names, visited);
            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression))
                return contains_assignment_expression(local->expression, names, visited);
            if (auto name_index = std::dynamic_pointer_cast<NameIndex>(expression))
                return contains_assignment_expression(name_index->expression, names, visited);
            if (auto expression_index = std::dynamic_pointer_cast<ExpressionIndex>(expression))
                return contains_assignment_expression(expression_index->expression, names, visited)
                    || contains_assignment_expression(expression_index->index, names, visited);
            if (auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression))
                return contains_assignment_expression(unary->expression, names, visited);
            if (auto binary = std::dynamic_pointer_cast<BinaryExpression>(expression))
                return contains_assignment_expression(binary->left, names, visited)
                    || contains_assignment_expression(binary->right, names, visited);
            if (auto call = std::dynamic_pointer_cast<FunctionCall>(expression)) {
                if (contains_assignment_expression(call->function, names, visited))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (contains_assignment_expression(argument, names, visited))
                        return true;
                }
                return false;
            }
            if (auto interpolated = std::dynamic_pointer_cast<InterpolatedStringLiteral>(expression)) {
                for (const auto& argument : interpolated->arguments) {
                    if (contains_assignment_expression(argument, names, visited))
                        return true;
                }
                return false;
            }
            if (auto table = std::dynamic_pointer_cast<TableLiteral>(expression)) {
                for (const auto& entry : table->entries) {
                    if (contains_assignment_expression(entry.key, names, visited)
                        || contains_assignment_expression(entry.value, names, visited)) {
                        return true;
                    }
                }
                return false;
            }
            if (auto list = std::dynamic_pointer_cast<ExpressionList>(expression)) {
                for (const auto& item : list->expressions) {
                    if (contains_assignment_expression(item, names, visited))
                        return true;
                }
                return false;
            }
            if (auto closure = std::dynamic_pointer_cast<Closure>(expression))
                return contains_assignment_statement(closure->block, names, visited);

            return false;
        }

        bool contains_assignment_statement(const std::shared_ptr<Statement>& statement,
                                           const std::unordered_set<std::string>& names,
                                           std::unordered_set<const void*>& visited)
        {
            if (!statement || !visited.insert(statement.get()).second)
                return false;

            if (auto assignment = std::dynamic_pointer_cast<Assignment>(statement))
                return names_intersect(get_assignment_target_names(assignment->variable), names)
                    || contains_assignment_expression(assignment->value, names, visited);
            if (auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(statement))
                return names_intersect(get_assignment_target_names(local_assignment->expression), names)
                    || contains_assignment_expression(local_assignment->value, names, visited);
            if (auto statement_expression = std::dynamic_pointer_cast<StatementExpression>(statement))
                return contains_assignment_expression(statement_expression->expression, names, visited);
            if (auto return_statement = std::dynamic_pointer_cast<Return>(statement)) {
                for (const auto& expression : return_statement->expressions) {
                    if (contains_assignment_expression(expression, names, visited))
                        return true;
                }
                return false;
            }
            if (auto block = std::dynamic_pointer_cast<Block>(statement)) {
                for (const auto& child : block->statements) {
                    if (contains_assignment_statement(child, names, visited))
                        return true;
                }
                return false;
            }
            if (auto if_else = std::dynamic_pointer_cast<IfElse>(statement))
                return contains_assignment_expression(if_else->condition, names, visited)
                    || contains_assignment_statement(if_else->if_body, names, visited)
                    || contains_assignment_statement(if_else->else_body, names, visited);
            if (auto while_loop = std::dynamic_pointer_cast<WhileLoop>(statement))
                return contains_assignment_expression(while_loop->condition, names, visited)
                    || contains_assignment_statement(while_loop->body, names, visited);
            if (auto repeat_until = std::dynamic_pointer_cast<RepeatUntil>(statement))
                return contains_assignment_expression(repeat_until->condition, names, visited)
                    || contains_assignment_statement(repeat_until->body, names, visited);
            if (auto for_numeric = std::dynamic_pointer_cast<ForLoopNumeric>(statement))
                return contains_assignment_statement(for_numeric->variable, names, visited)
                    || contains_assignment_expression(for_numeric->limit, names, visited)
                    || contains_assignment_expression(for_numeric->step, names, visited)
                    || contains_assignment_statement(for_numeric->body, names, visited);
            if (auto for_generic = std::dynamic_pointer_cast<ForLoopGeneric>(statement))
                return contains_assignment_expression(for_generic->values, names, visited)
                    || contains_assignment_statement(for_generic->body, names, visited);

            return false;
        }

        bool contains_method_call_expression(const std::shared_ptr<Expression>& expression,
                                             const std::string& method_name,
                                             std::unordered_set<const void*>& visited)
        {
            if (!expression || !visited.insert(expression.get()).second)
                return false;

            if (auto call = std::dynamic_pointer_cast<FunctionCall>(expression)) {
                auto name_index = std::dynamic_pointer_cast<NameIndex>(call->function);
                if (name_index && _stricmp(name_index->name.c_str(), method_name.c_str()) == 0)
                    return true;
                if (contains_method_call_expression(call->function, method_name, visited))
                    return true;
                for (const auto& argument : call->arguments) {
                    if (contains_method_call_expression(argument, method_name, visited))
                        return true;
                }
                return false;
            }
            if (auto group = std::dynamic_pointer_cast<ExpressionGroup>(expression))
                return contains_method_call_expression(group->expression, method_name, visited);
            if (auto local = std::dynamic_pointer_cast<LocalExpression>(expression))
                return contains_method_call_expression(local->expression, method_name, visited);
            if (auto name_index = std::dynamic_pointer_cast<NameIndex>(expression))
                return contains_method_call_expression(name_index->expression, method_name, visited);
            if (auto expression_index = std::dynamic_pointer_cast<ExpressionIndex>(expression))
                return contains_method_call_expression(expression_index->expression, method_name, visited)
                    || contains_method_call_expression(expression_index->index, method_name, visited);
            if (auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression))
                return contains_method_call_expression(unary->expression, method_name, visited);
            if (auto binary = std::dynamic_pointer_cast<BinaryExpression>(expression))
                return contains_method_call_expression(binary->left, method_name, visited)
                    || contains_method_call_expression(binary->right, method_name, visited);
            if (auto interpolated = std::dynamic_pointer_cast<InterpolatedStringLiteral>(expression)) {
                for (const auto& argument : interpolated->arguments) {
                    if (contains_method_call_expression(argument, method_name, visited))
                        return true;
                }
                return false;
            }
            if (auto table = std::dynamic_pointer_cast<TableLiteral>(expression)) {
                for (const auto& entry : table->entries) {
                    if (contains_method_call_expression(entry.key, method_name, visited)
                        || contains_method_call_expression(entry.value, method_name, visited)) {
                        return true;
                    }
                }
                return false;
            }
            if (auto list = std::dynamic_pointer_cast<ExpressionList>(expression)) {
                for (const auto& item : list->expressions) {
                    if (contains_method_call_expression(item, method_name, visited))
                        return true;
                }
                return false;
            }
            if (auto closure = std::dynamic_pointer_cast<Closure>(expression))
                return contains_method_call_statement(closure->block, method_name, visited);

            return false;
        }

        bool contains_method_call_statement(const std::shared_ptr<Statement>& statement,
                                            const std::string& method_name,
                                            std::unordered_set<const void*>& visited)
        {
            if (!statement || !visited.insert(statement.get()).second)
                return false;

            if (auto statement_expression = std::dynamic_pointer_cast<StatementExpression>(statement))
                return contains_method_call_expression(statement_expression->expression, method_name, visited);
            if (auto assignment = std::dynamic_pointer_cast<Assignment>(statement))
                return contains_method_call_expression(assignment->variable, method_name, visited)
                    || contains_method_call_expression(assignment->value, method_name, visited);
            if (auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(statement))
                return contains_method_call_expression(local_assignment->expression, method_name, visited)
                    || contains_method_call_expression(local_assignment->value, method_name, visited);
            if (auto return_statement = std::dynamic_pointer_cast<Return>(statement)) {
                for (const auto& expression : return_statement->expressions) {
                    if (contains_method_call_expression(expression, method_name, visited))
                        return true;
                }
                return false;
            }
            if (auto block = std::dynamic_pointer_cast<Block>(statement)) {
                for (const auto& child : block->statements) {
                    if (contains_method_call_statement(child, method_name, visited))
                        return true;
                }
                return false;
            }
            if (auto if_else = std::dynamic_pointer_cast<IfElse>(statement))
                return contains_method_call_expression(if_else->condition, method_name, visited)
                    || contains_method_call_statement(if_else->if_body, method_name, visited)
                    || contains_method_call_statement(if_else->else_body, method_name, visited);
            if (auto while_loop = std::dynamic_pointer_cast<WhileLoop>(statement))
                return contains_method_call_expression(while_loop->condition, method_name, visited)
                    || contains_method_call_statement(while_loop->body, method_name, visited);
            if (auto repeat_until = std::dynamic_pointer_cast<RepeatUntil>(statement))
                return contains_method_call_expression(repeat_until->condition, method_name, visited)
                    || contains_method_call_statement(repeat_until->body, method_name, visited);
            if (auto for_numeric = std::dynamic_pointer_cast<ForLoopNumeric>(statement))
                return contains_method_call_statement(for_numeric->variable, method_name, visited)
                    || contains_method_call_expression(for_numeric->limit, method_name, visited)
                    || contains_method_call_expression(for_numeric->step, method_name, visited)
                    || contains_method_call_statement(for_numeric->body, method_name, visited);
            if (auto for_generic = std::dynamic_pointer_cast<ForLoopGeneric>(statement))
                return contains_method_call_expression(for_generic->values, method_name, visited)
                    || contains_method_call_statement(for_generic->body, method_name, visited);

            return false;
        }

        bool is_typeof_call(const std::shared_ptr<Expression>& expression, std::shared_ptr<Expression>& argument)
        {
            argument.reset();

            auto call = std::dynamic_pointer_cast<FunctionCall>(expression ? expression->get_value() : nullptr);
            if (!call)
                return false;

            auto global = std::dynamic_pointer_cast<Global>(call->function);
            if (!global || global->value != "typeof")
                return false;

            if (call->arguments.empty())
                return false;

            argument = call->arguments.front();
            return true;
        }

        std::shared_ptr<Expression> normalize_condition_expression(const std::shared_ptr<IfElse>& branch)
        {
            if (!branch)
                return nullptr;

            auto condition_expression = branch->condition ? branch->condition->get_value() : branch->condition;
            auto binary = std::dynamic_pointer_cast<BinaryExpression>(condition_expression);
            if (!binary)
                return branch->condition;

            if (binary->operation != BinaryExpression::BinaryOperation::CompareEq
                && binary->operation != BinaryExpression::BinaryOperation::CompareNe) {
                return branch->condition;
            }

            std::shared_ptr<Expression> nil_check_expression;
            if (std::dynamic_pointer_cast<NilLiteral>(binary->left ? binary->left->get_value() : nullptr))
                nil_check_expression = binary->right;
            else if (std::dynamic_pointer_cast<NilLiteral>(binary->right ? binary->right->get_value() : nullptr))
                nil_check_expression = binary->left;

            std::shared_ptr<Expression> type_check_expression;
            if (!nil_check_expression) {
                std::shared_ptr<Expression> left_arg;
                if (binary->left && std::dynamic_pointer_cast<StringLiteral>(binary->right ? binary->right->get_value() : nullptr)
                    && is_typeof_call(binary->left, left_arg)) {
                    type_check_expression = left_arg;
                } else {
                    std::shared_ptr<Expression> right_arg;
                    if (binary->right && std::dynamic_pointer_cast<StringLiteral>(binary->left ? binary->left->get_value() : nullptr)
                        && is_typeof_call(binary->right, right_arg)) {
                        type_check_expression = right_arg;
                    }
                }
            }

            if (!nil_check_expression && !type_check_expression)
                return branch->condition;

            const bool is_type_check = static_cast<bool>(type_check_expression);
            auto checked_expression = nil_check_expression ? nil_check_expression : type_check_expression;
            if (!checked_expression || !branch->if_body)
                return branch->condition;

            const auto expression_names = checked_expression->get_names();
            if (expression_names.empty())
                return branch->condition;

            std::unordered_set<std::string> names;
            for (const auto& name : expression_names) {
                if (!name.empty())
                    names.insert(name);
            }
            if (names.empty())
                return branch->condition;

            std::unordered_set<const void*> visited;
            bool uses_expression = contains_dereference_statement(branch->if_body, names, visited);
            if (!uses_expression) {
                visited.clear();
                uses_expression = contains_assignment_statement(branch->if_body, names, visited);
            }

            if (!uses_expression) {
                const auto body_text = render_statement(branch->if_body);
                for (const auto& name : expression_names) {
                    if (!name.empty() && uses_dereference(body_text, name)) {
                        uses_expression = true;
                        break;
                    }
                }
            }

            if (!uses_expression && is_type_check
                && binary->operation == BinaryExpression::BinaryOperation::CompareNe) {
                visited.clear();
                if (contains_method_call_statement(branch->if_body, "IsA", visited))
                    uses_expression = true;
            }

            if (!uses_expression)
                return branch->condition;

            const auto flipped = binary->operation == BinaryExpression::BinaryOperation::CompareEq
                ? BinaryExpression::BinaryOperation::CompareNe
                : BinaryExpression::BinaryOperation::CompareEq;

            return std::make_shared<BinaryExpression>(binary->left, flipped, binary->right);
        }

        std::string canonicalize_name(const std::string& name)
        {
            if (name.empty())
                return name;

            if (name == "connect")
                return "Connect";
            if (name == "disconnect")
                return "Disconnect";
            if (name == "wait")
                return "Wait";
            return name;
        }
    }

    int Decleration::local_id_counter = 0;
    int Decleration::closure_id_counter = 0;
    int Decleration::upvalue_id_counter = 0;

    Output::Output(std::ostream& writer)
        : writer_(writer)
    {
    }

    int Output::indentation_level() const noexcept
    {
        return indentation_level_;
    }

    void Output::set_indentation_level(int value) noexcept
    {
        indentation_level_ = value;
    }

    int Output::position() const noexcept
    {
        return position_;
    }

    void Output::indent()
    {
        indentation_level_ += 1;
    }

    void Output::unindent()
    {
        indentation_level_ -= 1;
    }

    void Output::write(const std::string& value)
    {
        move_cursor();
        writer_ << value;
        position_ += static_cast<int>(value.size());
    }

    void Output::write_line(const std::string& value)
    {
        move_cursor();
        writer_ << value << '\n';
        position_ = 0;
    }

    void Output::flush()
    {
        writer_.flush();
    }

    void Output::move_cursor()
    {
        if (position_ == 0) {
            for (int i = indentation_level_; i != 0; --i) {
                writer_ << '\t';
                position_ += 1;
            }
        }
    }

    Decleration::Decleration(const LocalVariable& local_variable)
        : Decleration(local_variable.slot, local_variable.name, local_variable.start_pc)
    {
    }

    Decleration::Decleration(int reg, int loc, DeclerationType type)
        : reg(reg)
        , location(loc)
        , type(type)
    {
        switch (type) {
        case DeclerationType::Local:
            id = local_id_counter++;
            break;
        case DeclerationType::Closure:
            id = closure_id_counter++;
            break;
        case DeclerationType::Upvalue:
            id = upvalue_id_counter++;
            break;
        default:
            throw DecompilerException(Stage::Lifter, "Invalid DeclerationType");
        }
    }

    Decleration::Decleration(int reg, std::string n, int loc)
        : Decleration(reg, std::move(n), loc, DeclerationType::Local)
    {
    }

    Decleration::Decleration(int reg, std::string n, int loc, DeclerationType type)
        : Decleration(reg, loc, type)
    {
        name_ = std::move(n);
    }

    void Decleration::reset_counters()
    {
        local_id_counter = 0;
        closure_id_counter = 0;
        upvalue_id_counter = 0;
    }

    std::string Decleration::name() const
    {
        if (name_.has_value())
            return *name_;

        switch (type) {
        case DeclerationType::Local:
            return "var" + std::to_string(id);
        case DeclerationType::Closure:
            return "fun" + std::to_string(id);
        case DeclerationType::Upvalue:
            return "upval" + std::to_string(id);
        default:
            throw DecompilerException(Stage::Lifter, "Invalid DeclerationType");
        }
    }

    std::vector<std::string> Expression::get_names() const
    {
        return {};
    }

    std::shared_ptr<Expression> Expression::get_value()
    {
        return shared_from_this();
    }

    void Statement::write_sequence(Output& output, const std::vector<std::shared_ptr<Statement>>& statements)
    {
        for (std::size_t i = 0; i < statements.size(); ++i) {
            const auto& statement = statements[i];
            if (!statement) {
                output.write_line("--[[ skipped null statement ]]");
                continue;
            }

            if (statement->comment.has_value())
                output.write_line("-- " + *statement->comment);

            if (i > 0 && output.indentation_level() == 0 && is_function_statement(statement) && !is_function_statement(statements[i - 1]))
                output.write_line();

            statement->write(output);
            output.write_line();

            if (i + 1 < statements.size() && output.indentation_level() == 0 && is_function_statement(statement)
                && !is_function_statement(statements[i + 1])) {
                output.write_line();
            }

            if (std::dynamic_pointer_cast<Return>(statement))
                break;
        }
    }

    Global::Global(std::string value)
        : value(std::move(value))
    {
    }

    Global::Global(const std::vector<std::string>& value)
        : value(join_names(value))
    {
    }

    void Global::write(Output& output) const
    {
        output.write(value);
    }

    std::vector<std::string> Global::get_names() const
    {
        return { value };
    }

    void NilLiteral::write(Output& output) const
    {
        output.write("nil");
    }

    BooleanLiteral::BooleanLiteral(bool value)
        : value(value)
    {
    }

    void BooleanLiteral::write(Output& output) const
    {
        output.write(value ? "true" : "false");
    }

    NumberLiteral::NumberLiteral(double value)
        : value(value)
    {
    }

    void NumberLiteral::write(Output& output) const
    {
        output.write(format_double_value(value));
    }

    IntegerLiteral::IntegerLiteral(std::int64_t value)
        : value(value)
    {
    }

    void IntegerLiteral::write(Output& output) const
    {
        output.write(std::to_string(value));
    }

    StringLiteral::StringLiteral(std::string value)
        : value_(escape_string(std::move(value)))
    {
    }

    void StringLiteral::write(Output& output) const
    {
        output.write("\"" + value_ + "\"");
    }

    std::vector<std::string> StringLiteral::get_names() const
    {
        return { value_ };
    }

    const std::string& StringLiteral::value() const noexcept
    {
        return value_;
    }

    VectorLiteral::VectorLiteral(std::vector<float> value)
        : value(std::move(value))
    {
    }

    void VectorLiteral::write(Output& output) const
    {
        output.write(vector_to_string(value));
    }

    void Vararg::write(Output& output) const
    {
        output.write("...");
    }

    ExpressionGroup::ExpressionGroup(std::shared_ptr<Expression> expression)
        : expression(std::move(expression))
    {
    }

    void ExpressionGroup::write(Output& output) const
    {
        output.write("(");
        if (expression)
            expression->write(output);
        else
            output.write("nil");
        output.write(")");
    }

    std::vector<std::string> ExpressionGroup::get_names() const
    {
        return expression ? expression->get_names() : std::vector<std::string>{};
    }

    UnaryExpression::UnaryExpression(std::shared_ptr<Expression> expression, UnaryOperation operation)
        : operation(operation)
        , expression(std::move(expression))
    {
    }

    void UnaryExpression::write(Output& output) const
    {
        output.write(unary_operation_string(operation));
        if (operation == UnaryOperation::Not)
            output.write(" ");

        if (expression)
            expression->write(output);
        else
            output.write("nil");
    }

    std::string UnaryExpression::unary_operation_string(UnaryOperation operation)
    {
        switch (operation) {
        case UnaryOperation::Len:
            return "#";
        case UnaryOperation::Minus:
            return "-";
        case UnaryOperation::Not:
            return "not";
        default:
            throw DecompilerException(Stage::Lifter, "'UnaryOperationString' recieved unhandled operation type");
        }
    }

    BinaryExpression::BinaryExpression(std::shared_ptr<Expression> left,
                                       BinaryOperation operation,
                                       std::shared_ptr<Expression> right)
        : operation(operation)
        , left(std::move(left))
        , right(std::move(right))
    {
    }

    void BinaryExpression::write(Output& output) const
    {
        if (left)
            left->write(output);
        else
            output.write("nil");

        output.write(" " + binary_operation_char(operation) + " ");

        if (right)
            right->write(output);
        else
            output.write("nil");
    }

    int BinaryExpression::get_binary_operation_precedence(const std::shared_ptr<Expression>& expression)
    {
        auto local = std::dynamic_pointer_cast<LocalExpression>(expression);
        if (local && local->expression) {
            auto binary_expression = std::dynamic_pointer_cast<BinaryExpression>(local->expression);
            if (binary_expression)
                return get_binary_operation_precedence(binary_expression->operation);
        }

        return 0;
    }

    int BinaryExpression::get_binary_operation_precedence(BinaryOperation operation)
    {
        switch (operation) {
        case BinaryOperation::And:
        case BinaryOperation::Or:
            return 1;
        case BinaryOperation::CompareNe:
        case BinaryOperation::CompareEq:
        case BinaryOperation::CompareGe:
        case BinaryOperation::CompareGt:
        case BinaryOperation::CompareLe:
        case BinaryOperation::CompareLt:
            return 2;
        case BinaryOperation::Add:
        case BinaryOperation::Subtract:
            return 3;
        case BinaryOperation::Mulitply:
        case BinaryOperation::Divide:
        case BinaryOperation::FloorDivide:
        case BinaryOperation::Modulus:
            return 4;
        case BinaryOperation::Concat:
            return 5;
        case BinaryOperation::Power:
            return 6;
        default:
            return 0;
        }
    }

    std::string BinaryExpression::binary_operation_char(BinaryOperation operation)
    {
        switch (operation) {
        case BinaryOperation::Add:
            return "+";
        case BinaryOperation::Subtract:
            return "-";
        case BinaryOperation::Mulitply:
            return "*";
        case BinaryOperation::Divide:
            return "/";
        case BinaryOperation::FloorDivide:
            return "//";
        case BinaryOperation::Modulus:
            return "%";
        case BinaryOperation::Power:
            return "^";
        case BinaryOperation::Concat:
            return "..";
        case BinaryOperation::CompareNe:
            return "~=";
        case BinaryOperation::CompareEq:
            return "==";
        case BinaryOperation::CompareGe:
            return ">=";
        case BinaryOperation::CompareGt:
            return ">";
        case BinaryOperation::CompareLe:
            return "<=";
        case BinaryOperation::CompareLt:
            return "<";
        case BinaryOperation::And:
            return "and";
        case BinaryOperation::Or:
            return "or";
        default:
            throw DecompilerException(Stage::Lifter, "'BinaryOperationChar' got unexpected binary operation");
        }
    }

    BinaryExpression::BinaryOperation BinaryExpression::get_binary_operation(OpCode code)
    {
        switch (code) {
        case OpCode::ADDK:
        case OpCode::ADD:
            return BinaryOperation::Add;
        case OpCode::SUBK:
        case OpCode::SUB:
        case OpCode::SUBRK:
            return BinaryOperation::Subtract;
        case OpCode::MULK:
        case OpCode::MUL:
            return BinaryOperation::Mulitply;
        case OpCode::DIVK:
        case OpCode::DIV:
        case OpCode::DIVRK:
            return BinaryOperation::Divide;
        case OpCode::IDIVK:
        case OpCode::IDIV:
            return BinaryOperation::FloorDivide;
        case OpCode::MODK:
        case OpCode::MOD:
            return BinaryOperation::Modulus;
        case OpCode::POWK:
        case OpCode::POW:
            return BinaryOperation::Power;
        case OpCode::CONCAT:
            return BinaryOperation::Concat;
        case OpCode::JUMPIFEQ:
            return BinaryOperation::CompareNe;
        case OpCode::JUMPIFNOTEQ:
        case OpCode::JUMPXEQKNIL:
        case OpCode::JUMPXEQKB:
        case OpCode::JUMPXEQKN:
        case OpCode::JUMPXEQKS:
            return BinaryOperation::CompareEq;
        case OpCode::JUMPIFLE:
            return BinaryOperation::CompareGe;
        case OpCode::JUMPIFLT:
            return BinaryOperation::CompareGt;
        case OpCode::JUMPIFNOTLE:
            return BinaryOperation::CompareLe;
        case OpCode::JUMPIFNOTLT:
            return BinaryOperation::CompareLt;
        case OpCode::ORK:
        case OpCode::OR:
            return BinaryOperation::Or;
        case OpCode::ANDK:
        case OpCode::AND:
            return BinaryOperation::And;
        default:
            throw DecompilerException(Stage::Lifter, "'GetBinaryOperation' got unexpected operation code");
        }
    }

    LocalExpression::LocalExpression(std::shared_ptr<Expression> expression, std::shared_ptr<Decleration> decleration)
        : expression(std::move(expression))
        , decleration(std::move(decleration))
    {
    }

    void LocalExpression::write(Output& output) const
    {
        if (!decleration || decleration->referenced != 1 || !expression
            || std::dynamic_pointer_cast<NilLiteral>(expression)) {
            output.write(decleration ? decleration->name() : "var");
            return;
        }

        if (std::dynamic_pointer_cast<Closure>(expression))
            output.write("function");

        expression->write(output);
    }

    std::vector<std::string> LocalExpression::get_names() const
    {
        if (!expression || std::dynamic_pointer_cast<NilLiteral>(expression))
            return { decleration ? decleration->name() : std::string("var") };

        return expression->get_names();
    }

    std::shared_ptr<Expression> LocalExpression::get_value()
    {
        if (!expression || std::dynamic_pointer_cast<NilLiteral>(expression))
            return shared_from_this();

        return expression->get_value();
    }

    NameIndex::NameIndex(std::shared_ptr<Expression> expression, std::string name, bool is_self)
        : expression(std::move(expression))
        , name(std::move(name))
        , is_self(is_self)
    {
    }

    void NameIndex::write(Output& output) const
    {
        const std::string canonical_name = canonicalize_name(name);

        if (!expression) {
            output.write(canonical_name.empty() ? "unknown" : canonical_name);
            return;
        }

        expression->write(output);
        output.write(std::string(is_self ? ":" : ".") + canonical_name);
    }

    std::vector<std::string> NameIndex::get_names() const
    {
        if (!expression)
            return name.empty() ? std::vector<std::string>{} : std::vector<std::string>{ name };

        auto names = expression->get_names();
        names.push_back(name);
        return names;
    }

    ExpressionIndex::ExpressionIndex(std::shared_ptr<Expression> expression, std::shared_ptr<Expression> index)
        : expression(std::move(expression))
        , index(std::move(index))
    {
    }

    void ExpressionIndex::write(Output& output) const
    {
        if (expression)
            expression->write(output);
        else
            output.write("nil");
        output.write("[");
        if (index)
            index->write(output);
        else
            output.write("nil");
        output.write("]");
    }

    std::vector<std::string> ExpressionIndex::get_names() const
    {
        const auto expression_names = expression ? expression->get_names() : std::vector<std::string>{};
        const auto index_names = index ? index->get_names() : std::vector<std::string>{};
        return concat_names(expression_names, index_names);
    }

    ExpressionList::ExpressionList(int count)
    {
        expressions.reserve(static_cast<std::size_t>(count));
    }

    void ExpressionList::append(std::shared_ptr<Expression> expression)
    {
        expressions.push_back(std::move(expression));
    }

    void ExpressionList::write(Output& output) const
    {
        bool first = true;
        for (const auto& expression : expressions) {
            if (!first)
                output.write(", ");
            if (expression)
                expression->write(output);
            else
                output.write("nil");
            first = false;
        }
    }

    FunctionCall::FunctionCall(std::shared_ptr<Expression> function, std::vector<std::shared_ptr<Expression>> arguments)
        : function(std::move(function))
        , arguments(std::move(arguments))
    {
    }

    void FunctionCall::write(Output& output) const
    {
        if (function)
            function->write(output);
        else
            output.write("nil");

        output.write("(");
        bool first = true;
        for (const auto& argument : arguments) {
            if (first)
                first = false;
            else
                output.write(", ");

            if (argument)
                argument->write(output);
            else
                output.write("nil");
        }
        output.write(")");
    }

    std::vector<std::string> FunctionCall::get_names() const
    {
        if (!function)
            return {};

        auto names = function->get_names();
        if (!names.empty()) {
            for (const auto& expression : arguments) {
                if (!expression)
                    continue;

                auto local = std::dynamic_pointer_cast<LocalExpression>(expression);
                if (local && local->expression) {
                    const auto expression_names = local->expression->get_names();
                    names = concat_names(names, expression_names);
                }
            }
        }

        return names;
    }

    InterpolatedStringLiteral::InterpolatedStringLiteral(std::string value,
                                                         std::vector<std::shared_ptr<Expression>> arguments)
        : StringLiteral(std::move(value))
        , arguments(std::move(arguments))
    {
    }

    void InterpolatedStringLiteral::write(Output& output) const
    {
        output.write("`");
        int argument_index = 0;

        const auto words = split_string(value(), ' ');
        for (std::size_t i = 0; i < words.size(); ++i) {
            const std::string& word = words[i];
            if (!word.empty() && word[0] == '%') {
                output.write("{");
                if (argument_index < static_cast<int>(arguments.size()) && arguments[argument_index])
                    arguments[argument_index]->write(output);
                else
                    output.write("nil");
                output.write("}");
                ++argument_index;
            } else {
                output.write(word);
                if (i + 1 != words.size())
                    output.write(" ");
            }
        }

        output.write("`");
    }

    TableLiteral::TableLiteral(int size, bool is_list)
        : is_list(is_list)
        , is_dictionary(!is_list)
        , max_entries(0)
    {
        entries.reserve(static_cast<std::size_t>(size));
    }

    void TableLiteral::add_entry(Entry entry)
    {
        entries.push_back(std::move(entry));
    }

    void TableLiteral::write(Output& output) const
    {
        if (entries.empty()) {
            output.write("{}");
            return;
        }

        output.write("{ ");

        const bool items_on_newline = (is_list && entries.size() > 10) || (is_dictionary && entries.size() > 5);
        bool is_first = true;

        if (items_on_newline)
            output.indent();

        for (const auto& entry : entries) {
            if (!is_first)
                output.write(", ");
            else
                is_first = false;

            if (items_on_newline)
                output.write_line();

            if (entry.key) {
                if (std::dynamic_pointer_cast<NumberLiteral>(entry.key)) {
                    output.write("[");
                    entry.key->write(output);
                    output.write("]");
                } else if (auto string_key = std::dynamic_pointer_cast<StringLiteral>(entry.key)) {
                    output.write(string_key->value());
                } else {
                    entry.key->write(output);
                }

                output.write(" = ");
            }

            if (entry.value)
                entry.value->write(output);
            else
                output.write("nil");
        }

        if (items_on_newline) {
            output.unindent();
            output.write_line();
            output.write("}");
        } else {
            output.write(" }");
        }
    }

    Closure::Closure(std::vector<std::shared_ptr<Decleration>> arguments,
                     bool has_vararg,
                     std::shared_ptr<Block> block,
                     int function_id,
                     std::vector<std::string> upvalues,
                     std::optional<LineInfo> line_info)
        : arguments(std::move(arguments))
        , has_vararg(has_vararg)
        , block(std::move(block))
        , function_id(function_id)
        , line_info(std::move(line_info))
        , upvalues(std::move(upvalues))
    {
    }

    void Closure::write(Output& output) const
    {
        output.write("(");

        bool first = true;
        for (const auto& argument : arguments) {
            if (!first)
                output.write(", ");
            else
                first = false;

            output.write(argument ? argument->name() : "arg");
        }

        if (has_vararg)
            output.write((arguments.empty() ? "" : ", ") + std::string("..."));

        output.write(")");

        if (line_info.has_value()) {
            if (!line_info->abs_line_info_list.empty())
                output.write(" -- line: " + std::to_string(line_info->abs_line_info_list.front()));
            else if (!line_info->line_info_list.empty())
                output.write(" -- line: " + std::to_string(line_info->line_info_list.front()));
        }

        output.write_line();

        if (!upvalues.empty()) {
            output.indent();
            std::string upvalue_str;
            for (std::size_t i = 0; i < upvalues.size(); ++i) {
                if (i > 0) upvalue_str += ", ";
                upvalue_str += upvalues[i];
            }
            output.write_line("-- upvalues: " + upvalue_str);
            output.unindent();
        }

        if (block)
            block->write(output);
        output.write("end");
    }

    StatementExpression::StatementExpression(std::shared_ptr<Expression> expression)
        : expression(std::move(expression))
    {
    }

    void StatementExpression::write(Output& output) const
    {
        if (expression)
            expression->write(output);
        else
            output.write("nil");
    }

    Assignment::Assignment(std::shared_ptr<Expression> variable, std::shared_ptr<Expression> value)
        : variable(std::move(variable))
        , value(std::move(value))
    {
    }

    void Assignment::write(Output& output) const
    {
        const auto should_render_as_nil = [](const std::shared_ptr<Expression>& expression) -> bool {
            if (std::dynamic_pointer_cast<NilLiteral>(expression))
                return true;

            auto local = std::dynamic_pointer_cast<LocalExpression>(expression);
            if (!local)
                return false;

            if (local->expression && !std::dynamic_pointer_cast<NilLiteral>(local->expression))
                return false;

            return local->decleration && local->decleration->type == Decleration::DeclerationType::Local
                && local->decleration->name().rfind("var", 0) == 0;
        };

        if (!variable || std::dynamic_pointer_cast<NilLiteral>(variable)) {
            output.write("--[[ skipped invalid assignment ]]");
            return;
        }

        if (should_render_as_nil(value)) {
            variable->write(output);
            output.write(" = nil");
            return;
        }

        if (!value) {
            variable->write(output);
            output.write(" = nil");
            return;
        }

        auto local_value = std::dynamic_pointer_cast<LocalExpression>(value);
        if (local_value && std::dynamic_pointer_cast<Closure>(local_value->expression)) {
            output.write("function ");
            variable->write(output);
            local_value->expression->write(output);
            output.write_line();
            return;
        }

        variable->write(output);
        output.write(" = ");
        value->write(output);
    }

    LocalAssignment::LocalAssignment(std::shared_ptr<LocalExpression> expression)
        : expression(expression)
        , value(expression ? expression->expression : nullptr)
    {
    }

    LocalAssignment::LocalAssignment(std::shared_ptr<Expression> expression, std::shared_ptr<Expression> value)
        : expression(std::move(expression))
        , value(std::move(value))
    {
    }

    bool LocalAssignment::try_get_variable(std::shared_ptr<LocalExpression>& variable) const
    {
        variable = std::dynamic_pointer_cast<LocalExpression>(expression);
        return static_cast<bool>(variable);
    }

    bool LocalAssignment::try_get_variables(std::shared_ptr<ExpressionList>& variable) const
    {
        variable = std::dynamic_pointer_cast<ExpressionList>(expression);
        return static_cast<bool>(variable);
    }

    void LocalAssignment::write(Output& output) const
    {
        const auto should_render_as_nil = [](const std::shared_ptr<Expression>& expression) -> bool {
            if (std::dynamic_pointer_cast<NilLiteral>(expression))
                return true;

            auto local = std::dynamic_pointer_cast<LocalExpression>(expression);
            if (!local)
                return false;

            if (local->expression && !std::dynamic_pointer_cast<NilLiteral>(local->expression))
                return false;

            return local->decleration && local->decleration->type == Decleration::DeclerationType::Local
                && local->decleration->name().rfind("var", 0) == 0;
        };

        if (!expression || std::dynamic_pointer_cast<NilLiteral>(expression)) {
            output.write("--[[ skipped invalid local assignment ]]");
            return;
        }

        output.write("local ");

        if (std::dynamic_pointer_cast<Closure>(value)) {
            output.write("function ");
            expression->write(output);
            value->write(output);
            output.write_line();
        } else if (!value) {
            expression->write(output);
            output.write(" = nil");
        } else if (should_render_as_nil(value)) {
            expression->write(output);
            output.write(" = nil");
        } else {
            expression->write(output);
            output.write(" = ");
            value->write(output);
        }
    }

    Return::Return(std::vector<std::shared_ptr<Expression>> expressions)
        : expressions(std::move(expressions))
    {
    }

    void Return::write(Output& output) const
    {
        output.write("return ");

        bool first = true;
        for (const auto& expression : expressions) {
            if (!expression)
                continue;

            if (!first)
                output.write(", ");
            expression->write(output);
            first = false;
        }
    }

    Block::Block(std::vector<std::shared_ptr<Statement>> statements)
        : statements(std::move(statements))
    {
    }

    void Block::write(Output& output) const
    {
        output.indent();
        Statement::write_sequence(output, statements);
        output.unindent();
    }

    void Block::add_statement(const std::shared_ptr<Statement>& statement, int pc)
    {
        statements.push_back(statement);
        pc_map.emplace(pc, statement);
    }

    void Block::add_statement(const std::shared_ptr<Expression>& statement, int pc)
    {
        add_statement(std::make_shared<StatementExpression>(statement), pc);
    }

    OuterBlock::OuterBlock(std::vector<std::shared_ptr<Statement>> statements)
        : Block(std::move(statements))
    {
    }

    OuterBlock::OuterBlock(const std::shared_ptr<Block>& block)
        : Block(block ? block->statements : std::vector<std::shared_ptr<Statement>>{})
    {
    }

    void OuterBlock::write(Output& output) const
    {
        Statement::write_sequence(output, statements);
    }

    IfElse::IfElse(std::shared_ptr<Expression> condition, std::shared_ptr<Block> if_body)
        : condition(std::move(condition))
        , if_body(std::move(if_body))
    {
    }

    void IfElse::write(Output& output) const
    {
        auto write_branch_body = [&](auto&& self, const std::shared_ptr<IfElse>& branch) -> void {
            const bool has_if_body_statements = branch->if_body && !branch->if_body->statements.empty();

            if (branch->if_body)
                branch->if_body->write(output);
            else
                output.write_line("--[[ skipped empty if-body ]]");

            if (auto elseif_branch = std::dynamic_pointer_cast<IfElse>(branch->else_body)) {
                if (has_if_body_statements) {
                    const auto condition_expression = normalize_condition_expression(elseif_branch);
                    output.write("elseif ");
                    if (condition_expression)
                        condition_expression->write(output);
                    else
                        output.write("nil");
                    output.write_line(" then");
                    self(self, elseif_branch);
                    return;
                }

                output.write("else");
                output.write_line();
                output.indent();
                branch->else_body->write(output);
                output.unindent();
                output.write("end");
                return;
            }

            if (branch->else_body) {
                const bool else_block = std::dynamic_pointer_cast<Block>(branch->else_body) != nullptr;
                output.write("else");
                if (else_block)
                    output.write_line();
                branch->else_body->write(output);
                if (else_block)
                    output.write("end");
                return;
            }

            output.write("end");
        };

        auto branch = std::make_shared<IfElse>(*this);
        const auto condition_expression = normalize_condition_expression(branch);
        if (!condition_expression) {
            if (branch->if_body)
                branch->if_body->write(output);
            return;
        }

        output.write("if ");
        condition_expression->write(output);
        output.write_line(" then");
        write_branch_body(write_branch_body, branch);
    }

    WhileLoop::WhileLoop(std::shared_ptr<Expression> condition, std::shared_ptr<Block> body)
        : condition(std::move(condition))
        , body(std::move(body))
    {
    }

    void WhileLoop::write(Output& output) const
    {
        output.write("while ");
        if (condition)
            condition->write(output);
        else
            output.write("nil");
        output.write_line(" do");
        if (body)
            body->write(output);
        output.write("end");
    }

    RepeatUntil::RepeatUntil(std::shared_ptr<Expression> condition, std::shared_ptr<Block> body)
        : condition(std::move(condition))
        , body(std::move(body))
    {
    }

    void RepeatUntil::write(Output& output) const
    {
        output.write_line("repeat");
        if (body)
            body->write(output);
        output.write("until ");
        if (condition)
            condition->write(output);
        else
            output.write("nil");
    }

    ForLoopNumeric::ForLoopNumeric(std::shared_ptr<Assignment> variable,
                                   std::shared_ptr<Expression> limit,
                                   std::shared_ptr<Expression> step,
                                   std::shared_ptr<Block> body)
        : variable(std::move(variable))
        , limit(std::move(limit))
        , step(std::move(step))
        , body(std::move(body))
    {
    }

    void ForLoopNumeric::write(Output& output) const
    {
        output.write("for ");
        if (variable)
            variable->write(output);
        else
            output.write("var0 = nil");
        output.write(", ");
        if (limit)
            limit->write(output);
        else
            output.write("nil");
        output.write(", ");
        if (step)
            step->write(output);
        else
            output.write("nil");
        output.write_line(" do");
        if (body)
            body->write(output);
        output.write("end");
    }

    ForLoopGeneric::ForLoopGeneric(std::vector<std::shared_ptr<Decleration>> variables,
                                   std::shared_ptr<ExpressionList> values,
                                   std::shared_ptr<Block> body)
        : variables(std::move(variables))
        , values(std::move(values))
        , body(std::move(body))
    {
    }

    void ForLoopGeneric::write(Output& output) const
    {
        output.write("for ");

        bool first = true;
        for (const auto& decl : variables) {
            if (!first)
                output.write(", ");
            output.write(decl ? decl->name() : "var");
            first = false;
        }

        output.write(" in ");

        int last = values ? static_cast<int>(values->expressions.size()) - 1 : -1;
        while (last >= 0 && !values->expressions[static_cast<std::size_t>(last)])
            --last;

        for (int i = 0; i <= last; ++i) {
            if (i != 0)
                output.write(", ");
            const auto& expression = values->expressions[static_cast<std::size_t>(i)];
            if (expression)
                expression->write(output);
            else
                output.write("nil");
        }

        output.write_line(" do");
        if (body)
            body->write(output);
        output.write("end");
    }

    Builtin::Builtin(BuiltinFunction function, std::shared_ptr<Expression> expression)
        : function(function)
        , expression(std::move(expression))
    {
    }

    Builtin Builtin::from_id(std::uint8_t id)
    {
        const auto function = static_cast<BuiltinFunction>(id);
        if (function == BuiltinFunction::VECTOR) {
            return Builtin(function, std::make_shared<NameIndex>(std::make_shared<Global>("Vector3"), "new"));
        }

        std::string raw = builtin_name(function);
        raw = to_lower_ascii(raw);
        const auto names = split_string(raw, '_');

        std::shared_ptr<Expression> expression = std::make_shared<Global>(names[0]);
        for (std::size_t i = 1; i < names.size(); ++i)
            expression = std::make_shared<NameIndex>(expression, names[i]);

        return Builtin(function, expression);
    }

    Namer::Namer(Registers& registers)
        : registers_(registers)
    {
    }

    std::shared_ptr<Decleration> Namer::create_decleration(int reg,
                                                           const std::shared_ptr<Expression>& expression,
                                                           const std::shared_ptr<Block>& block,
                                                           Decleration::DeclerationType type,
                                                           bool is_regular)
    {
        if (is_regular)
            return create_regular_decleration(reg, expression, block, type);

        return create_named_decleration(reg, expression, block, type);
    }

    void Namer::purify_variable_names()
    {
        auto decl_copy = registers_.get_decleration_dict();
        for (const auto& decl_pair : decl_copy) {
            const auto& decl = decl_pair.second;
            if (!decl)
                continue;

            const std::string name = decl->name();
            const std::size_t pos = name.find("_v");
            if (pos == std::string::npos)
                continue;

            const std::string real_name = name.substr(0, pos);
            auto cleaned = std::make_shared<Decleration>(decl->reg, update_name(real_name), decl->location, decl->type);
            cleaned->id = decl->id;
            cleaned->referenced = decl->referenced;
            registers_.set_decleration(decl_pair.first, cleaned);
        }
    }

    std::shared_ptr<Decleration> Namer::create_regular_decleration(int reg,
                                                                   const std::shared_ptr<Expression>& expression,
                                                                   const std::shared_ptr<Block>& block,
                                                                   Decleration::DeclerationType type)
    {
        if (std::dynamic_pointer_cast<Closure>(expression))
            return std::make_shared<Decleration>(reg, static_cast<int>(block->statements.size()), Decleration::DeclerationType::Closure);

        return std::make_shared<Decleration>(reg, static_cast<int>(block->statements.size()), type);
    }

    std::shared_ptr<Decleration> Namer::create_named_decleration(int reg,
                                                                 const std::shared_ptr<Expression>& expression,
                                                                 const std::shared_ptr<Block>& block,
                                                                 Decleration::DeclerationType type)
    {
        const auto name = get_name(expression);
        if (name.has_value())
            return std::make_shared<Decleration>(reg, update_name(*name), static_cast<int>(block->statements.size()), type);

        return create_regular_decleration(reg, expression, block, type);
    }

    std::optional<std::string> Namer::get_name(const std::shared_ptr<Expression>& expression)
    {
        auto name_index = std::dynamic_pointer_cast<NameIndex>(expression);
        if (name_index) {
            const auto friendly_name = try_get_friendly_name(name_index);
            if (friendly_name.has_value())
                return friendly_name;
            return name_index->name;
        }

        auto call = std::dynamic_pointer_cast<FunctionCall>(expression);
        if (call) {
            std::string friendly_call;
            if (try_get_friendly_call_name(call, friendly_call))
                return friendly_call;

            const auto names = call->get_names();
            if (names.empty())
                return std::nullopt;

            if (names.size() == 3 && names[0] == "game" && names[1] == "GetService")
                return normalize_identifier(names[2]) + "Service";
        }

        return std::nullopt;
    }

    std::optional<std::string> Namer::try_get_friendly_name(const std::shared_ptr<NameIndex>& name_index)
    {
        if (!name_index || name_index->name.empty())
            return std::nullopt;

        auto global = std::dynamic_pointer_cast<Global>(name_index->expression);
        if (global && global->value == "Instance" && name_index->name == "new")
            return std::string("instance");

        return std::nullopt;
    }

    bool Namer::try_get_friendly_call_name(const std::shared_ptr<FunctionCall>& call, std::string& friendly_name)
    {
        friendly_name.clear();

        auto name_index = std::dynamic_pointer_cast<NameIndex>(call ? call->function : nullptr);
        if (!name_index)
            return false;

        const auto first_string = get_string_argument(call, 0);
        const std::string& method_name = name_index->name;

        if (method_name == "GetService" && first_string.has_value()) {
            friendly_name = normalize_identifier(*first_string) + "Service";
            return true;
        }

        if ((method_name == "FindFirstChild" || method_name == "WaitForChild" || method_name == "FindFirstAncestor")
            && first_string.has_value()) {
            friendly_name = normalize_identifier(*first_string);
            return true;
        }

        if (method_name == "LoadAnimation") {
            friendly_name = "animationTrack";
            return true;
        }

        if (method_name == "GetChildren") {
            friendly_name = "children";
            return true;
        }

        if (method_name == "GetDescendants") {
            friendly_name = "descendants";
            return true;
        }

        if (method_name == "GetPlayingAnimationTracks") {
            friendly_name = "animationTracks";
            return true;
        }

        if ((method_name == "FindFirstChildOfClass" || method_name == "FindFirstChildWhichIsA")) {
            friendly_name = first_string.has_value() ? normalize_identifier(*first_string) : "instance";
            return true;
        }

        if (method_name == "GetAttribute") {
            friendly_name = "attributeValue";
            return true;
        }

        if (method_name == "GetAttributeChangedSignal") {
            friendly_name = "attributeSignal";
            return true;
        }

        if (method_name == "GetScale") {
            friendly_name = "scale";
            return true;
        }

        if (method_name == "GetPropertyChangedSignal") {
            friendly_name = "propertySignal";
            return true;
        }

        if (method_name == "GetMarkerReachedSignal") {
            friendly_name = "markerSignal";
            return true;
        }

        if (method_name == "GetPivot") {
            friendly_name = "pivot";
            return true;
        }

        if (method_name == "GetPrimaryPartCFrame") {
            friendly_name = "primaryPartCFrame";
            return true;
        }

        if (method_name == "GetState") {
            friendly_name = "state";
            return true;
        }

        if (method_name == "GetStatus") {
            friendly_name = "status";
            return true;
        }

        auto global = std::dynamic_pointer_cast<Global>(name_index->expression);
        if (global && global->value == "Instance" && method_name == "new" && first_string.has_value()) {
            friendly_name = normalize_identifier(*first_string);
            return true;
        }

        return false;
    }

    std::optional<std::string> Namer::get_string_argument(const std::shared_ptr<FunctionCall>& call, int index)
    {
        if (!call || index < 0 || index >= static_cast<int>(call->arguments.size()))
            return std::nullopt;

        const auto& argument = call->arguments[static_cast<std::size_t>(index)];
        const auto value = argument ? argument->get_value() : nullptr;
        auto literal = std::dynamic_pointer_cast<StringLiteral>(value);
        if (!literal)
            return std::nullopt;

        return literal->value();
    }

    std::string Namer::normalize_identifier(const std::string& value)
    {
        if (value.empty())
            return value;

        std::string result;
        bool capitalize_next = false;

        for (unsigned char ch : value) {
            if (std::isalnum(ch) != 0) {
                if (result.empty())
                    result.push_back(static_cast<char>(std::tolower(ch)));
                else if (capitalize_next)
                    result.push_back(static_cast<char>(std::toupper(ch)));
                else
                    result.push_back(static_cast<char>(ch));

                capitalize_next = false;
            } else if (!result.empty()) {
                capitalize_next = true;
            }
        }

        if (result.empty())
            return to_lower_ascii(value);

        return result;
    }

    std::string Namer::update_name(const std::string& name)
    {
        const auto decls = registers_.get_declerations();
        const std::string prefix = name + "_v";
        int count = 0;
        for (const auto& decl : decls) {
            if (decl && decl->name().rfind(prefix, 0) == 0)
                ++count;
        }

        return name + "_v" + std::to_string(count);
    }

    Registers::Registers(const Function& function,
                         std::unordered_map<int, std::shared_ptr<Decleration>> declerations,
                         std::unordered_map<int, std::shared_ptr<Expression>> expressions,
                         const DecompilerOptions& options)
        : count(function.max_stack_size)
        , declerations_(std::move(declerations))
        , expressions_(std::move(expressions))
        , options_(&options)
        , namer_(*this)
    {
    }

    Registers::Registers(const Function& function, const DecompilerOptions& options)
        : Registers(function, {}, {}, options)
    {
    }

    Registers::Registers(const Registers& registers)
        : count(registers.count)
        , top(registers.top)
        , reassign_occupied_registers(registers.reassign_occupied_registers)
        , declerations_(registers.declerations_)
        , expressions_(registers.expressions_)
        , options_(registers.options_)
        , namer_(*this)
    {
    }

    void Registers::load_register(int reg,
                                  const std::shared_ptr<Expression>& expression,
                                  const std::shared_ptr<Block>& block,
                                  int pc,
                                  Decleration::DeclerationType type)
    {
        auto local = load_temp_register(reg, expression, block, type);
        block->add_statement(std::make_shared<LocalAssignment>(local), pc);
    }

    std::shared_ptr<LocalExpression> Registers::load_temp_register(int reg,
                                                                   const std::shared_ptr<Expression>& expression,
                                                                   const std::shared_ptr<Block>& block,
                                                                   Decleration::DeclerationType type)
    {
        auto decleration = namer_.create_decleration(reg, expression, block, type, !options_->variable_name_guessing);
        auto local = std::make_shared<LocalExpression>(expression, decleration);
        set_decleration(reg, decleration);
        set_expression(reg, local);
        top = reg;
        return local;
    }

    void Registers::free_registers(const std::shared_ptr<Block>& block)
    {
        int locals_count = 0;
        int upvalues_count = 0;
        int closures_count = 0;

        for (int i = 0; i < static_cast<int>(block->statements.size()); ++i) {
            auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(block->statements[static_cast<std::size_t>(i)]);
            if (!local_assignment)
                continue;

            std::shared_ptr<LocalExpression> variable;
            if (local_assignment->try_get_variable(variable)) {
                if (variable && variable->decleration && variable->decleration->referenced == 1) {
                    block->statements.erase(block->statements.begin() + i);
                    --i;
                } else if (variable && variable->decleration && declerations_.contains(variable->decleration->reg)) {
                    switch (variable->decleration->type) {
                    case Decleration::DeclerationType::Local:
                        declerations_[variable->decleration->reg]->id = locals_count++;
                        break;
                    case Decleration::DeclerationType::Upvalue:
                        declerations_[variable->decleration->reg]->id = upvalues_count++;
                        break;
                    case Decleration::DeclerationType::Closure:
                        declerations_[variable->decleration->reg]->id = closures_count++;
                        break;
                    }
                }
            } else {
                std::shared_ptr<ExpressionList> expressions;
                if (local_assignment->try_get_variables(expressions) && expressions) {
                    for (const auto& expression : expressions->expressions) {
                        auto local = std::dynamic_pointer_cast<LocalExpression>(expression);
                        if (!local || !local->decleration)
                            continue;

                        if (!declerations_.contains(local->decleration->reg))
                            continue;

                        switch (local->decleration->type) {
                        case Decleration::DeclerationType::Local:
                            declerations_[local->decleration->reg]->id = locals_count++;
                            break;
                        case Decleration::DeclerationType::Upvalue:
                            declerations_[local->decleration->reg]->id = upvalues_count++;
                            break;
                        case Decleration::DeclerationType::Closure:
                            declerations_[local->decleration->reg]->id = closures_count++;
                            break;
                        }
                    }
                }
            }
        }

        namer_.purify_variable_names();
        declerations_.clear();
        expressions_.clear();
    }

    void Registers::free_register(int reg, const std::shared_ptr<Block>&)
    {
        auto decleration = get_decleration(reg, false);
        if (decleration) {
            declerations_.erase(reg);
            expressions_.erase(reg);
        }
    }

    void Registers::move_register(int from_register, int to_register)
    {
        auto decleration = get_decleration(from_register);
        set_decleration(to_register, decleration);
        set_expression(to_register, expressions_.at(from_register));
    }

    std::vector<std::shared_ptr<Decleration>> Registers::get_declerations() const
    {
        std::vector<std::shared_ptr<Decleration>> result;
        result.reserve(declerations_.size());
        std::vector<std::pair<int, std::shared_ptr<Decleration>>> ordered;
        ordered.reserve(declerations_.size());
        for (const auto& [reg, decl] : declerations_)
            ordered.emplace_back(reg, decl);

        std::sort(ordered.begin(), ordered.end(), [](const auto& left, const auto& right) {
            return left.first < right.first;
        });

        for (const auto& [_, decl] : ordered)
            result.push_back(decl);
        return result;
    }

    std::vector<std::shared_ptr<Decleration>> Registers::get_argument_declerations(int count) const
    {
        std::vector<std::shared_ptr<Decleration>> result;
        if (count <= 0)
            return result;

        result.reserve(static_cast<std::size_t>(count));
        for (int reg = 0; reg < count; ++reg) {
            auto it = declerations_.find(reg);
            if (it != declerations_.end())
                result.push_back(it->second);
            else
                result.push_back(std::make_shared<Decleration>(reg, "arg" + std::to_string(reg + 1), 0));
        }

        return result;
    }

    std::unordered_map<int, std::shared_ptr<Decleration>>& Registers::get_decleration_dict()
    {
        return declerations_;
    }

    std::shared_ptr<Decleration> Registers::get_decleration(int reg, bool reference)
    {
        auto it = declerations_.find(reg);
        if (it == declerations_.end())
            return nullptr;

        auto decleration = it->second;
        if (reference && decleration)
            decleration->referenced += 1;

        set_decleration(reg, decleration);
        return decleration;
    }

    bool Registers::is_empty(int reg) const
    {
        return !(declerations_.contains(reg) && expressions_.contains(reg));
    }

    void Registers::set_decleration(int reg, const std::shared_ptr<Decleration>& decleration)
    {
        declerations_.erase(reg);
        declerations_.emplace(reg, decleration);
    }

    std::shared_ptr<Expression> Registers::get_expression(int reg, bool reference)
    {
        auto decleration = get_decleration(reg, reference);
        auto it = expressions_.find(reg);
        if (it == expressions_.end())
            return nullptr;

        if (decleration) {
            auto local = std::dynamic_pointer_cast<LocalExpression>(it->second);
            if (local)
                local->decleration = decleration;
        }

        return it->second;
    }

    std::shared_ptr<Expression> Registers::get_expression_value(int reg)
    {
        auto local = std::dynamic_pointer_cast<LocalExpression>(get_expression(reg, false));
        return local ? local->expression : nullptr;
    }

    std::shared_ptr<Expression> Registers::get_ref_expression_value(int reg)
    {
        auto local = std::dynamic_pointer_cast<LocalExpression>(get_expression(reg, true));
        return local ? local->expression : nullptr;
    }

    void Registers::set_expression(int reg, const std::shared_ptr<Expression>& expression)
    {
        expressions_[reg] = expression;
    }

    Lifter::Lifter(const Chunk& chunk, const DecompilerOptions& options)
        : chunk_(chunk)
        , options_(options)
    {
    }

    std::shared_ptr<OuterBlock> Lifter::lift_program()
    {
        const auto main = chunk_.functions[static_cast<std::size_t>(chunk_.main_index)];
        Registers registers = create_registers(main);
        auto block = std::make_shared<OuterBlock>(lift_block(main, registers));
        Decleration::reset_counters();
        return block;
    }

    std::shared_ptr<Block> Lifter::lift_block(const std::shared_ptr<Function>& function,
                                              Registers& registers,
                                              int pc_start,
                                              int pc_stop)
    {
        if (pc_stop == -1)
            pc_stop = static_cast<int>(function->instructions.size());

        auto block = std::make_shared<Block>();

        for (int pc = pc_start; pc < pc_stop; ++pc) {
            Instruction instruction = function->instructions[static_cast<std::size_t>(pc)];
            const OpProperties properties = instruction.properties();

            try {
                switch (properties.code) {
                case OpCode::LOADKX:
                case OpCode::LOADK: {
                    std::shared_ptr<Constant> target = properties.code == OpCode::LOADK
                        ? function->constants[static_cast<std::size_t>(instruction.d())]
                        : function->get_constant(static_cast<std::size_t>(++pc));
                    registers.load_register(instruction.a(), constant_to_expression(target), block, pc);
                    break;
                }
                case OpCode::LOADN: {
                    registers.load_register(instruction.a(), std::make_shared<NumberLiteral>(instruction.d()), block, pc);
                    break;
                }
                case OpCode::GETGLOBAL: {
                    const auto target = function->get_constant(static_cast<std::size_t>(++pc));
                    registers.load_register(instruction.a(), get_constant_as_global(target), block, pc);
                    break;
                }
                case OpCode::SETGLOBAL: {
                    const auto target = function->get_constant(static_cast<std::size_t>(++pc));
                    block->add_statement(std::make_shared<Assignment>(get_constant_as_global(target), registers.get_expression(instruction.a())), pc);
                    break;
                }
                case OpCode::GETIMPORT: {
                    auto target = std::dynamic_pointer_cast<ImportConstant>(function->constants[static_cast<std::size_t>(instruction.d())]);
                    if (!target)
                        throw DecompilerException(Stage::Lifter, "GETIMPORT expected ImportConstant");

                    if (target->value().size() > 1) {
                        std::shared_ptr<Expression> expression = std::make_shared<NameIndex>(
                            std::make_shared<Global>(target->value()[0]->value()),
                            target->value()[1]->value());

                        if (target->value().size() > 2)
                            expression = std::make_shared<NameIndex>(expression, target->value()[2]->value());

                        registers.load_register(instruction.a(), expression, block, pc);
                    } else {
                        registers.load_register(instruction.a(), get_constant_as_global(target), block, pc);
                    }

                    ++pc;
                    break;
                }
                case OpCode::NAMECALL:
                case OpCode::NAMECALLUDATA:
                case OpCode::GETTABLEKS:
                case OpCode::GETUDATAKS: {
                    const Instruction aux_instruction = function->instructions[static_cast<std::size_t>(++pc)];
                    const bool uses_udata_aux = properties.code == OpCode::GETUDATAKS || properties.code == OpCode::NAMECALLUDATA;
                    std::shared_ptr<Constant> target = uses_udata_aux
                        ? function->constants[static_cast<std::size_t>(aux_instruction.value() & 0xffffu)]
                        : function->get_constant(static_cast<std::size_t>(pc));
                    auto string_target = std::dynamic_pointer_cast<StringConstant>(target);
                    const std::string target_value = string_target ? string_target->value() : std::string{};

                    const bool is_namecall = properties.code == OpCode::NAMECALL || properties.code == OpCode::NAMECALLUDATA;
                    std::shared_ptr<Expression> name_expression = registers.get_expression(instruction.b());
                    std::shared_ptr<Expression> expression = std::make_shared<NameIndex>(name_expression, target_value, is_namecall);

                    if (is_namecall && target_value == "format") {
                        auto name_index = std::dynamic_pointer_cast<NameIndex>(expression);
                        if (options_.prefer_string_interpolation) {
                            auto local_expression = std::dynamic_pointer_cast<LocalExpression>(name_index ? name_index->expression : nullptr);
                            auto literal = std::dynamic_pointer_cast<StringLiteral>(local_expression ? local_expression->expression : nullptr);
                            if (literal)
                                expression = std::make_shared<InterpolatedStringLiteral>(literal->value(), std::vector<std::shared_ptr<Expression>>{});
                        } else if (name_index) {
                            name_index->expression = std::make_shared<ExpressionGroup>(name_index->expression);
                            expression = name_index;
                        }
                    }

                    registers.load_register(instruction.a(), expression, block, pc);
                    break;
                }
                case OpCode::GETTABLEN: {
                    auto index = std::make_shared<ExpressionIndex>(
                        registers.get_expression(instruction.b()),
                        std::make_shared<NumberLiteral>(instruction.c() + 1));
                    registers.load_register(instruction.a(), index, block, pc);
                    break;
                }
                case OpCode::GETTABLE: {
                    auto expression_index = std::make_shared<ExpressionIndex>(
                        registers.get_expression(instruction.b()),
                        registers.get_expression(instruction.c()));
                    registers.load_register(instruction.a(), expression_index, block, pc);
                    break;
                }
                case OpCode::FASTCALL:
                case OpCode::FASTCALL1:
                case OpCode::FASTCALL2:
                case OpCode::FASTCALL2K:
                case OpCode::FASTCALL3:
                case OpCode::CALL: {
                    std::optional<Builtin> builtin;
                    int fastcall_pc = pc;
                    Instruction fastcall_instruction = instruction;

                    if (properties.code == OpCode::FASTCALL || properties.code == OpCode::FASTCALL1 || properties.code == OpCode::FASTCALL2
                        || properties.code == OpCode::FASTCALL2K || properties.code == OpCode::FASTCALL3) {
                        builtin = Builtin::from_id(fastcall_instruction.a());
                        instruction = function->instructions[static_cast<std::size_t>(pc += fastcall_instruction.c() + 1)];
                    }

                    std::vector<std::shared_ptr<Expression>> arguments;
                    std::vector<int> fastcall_registers_to_free;

                    std::shared_ptr<Expression> call_function = builtin.has_value() ? builtin->expression : registers.get_expression(instruction.a());
                    if (!call_function)
                        call_function = std::make_shared<NilLiteral>();

                    if (!builtin.has_value() || fastcall_instruction.properties().code == OpCode::FASTCALL) {
                        const int num_args = instruction.b() > 0 ? instruction.b() : (registers.top - instruction.a()) + 1;
                        for (int slot = 1 + is_self(call_function); slot < num_args; ++slot) {
                            const int reg = instruction.a() + slot;
                            auto expression = registers.get_expression(reg);
                            if (expression) {
                                arguments.push_back(expression);
                                registers.free_register(reg, block);
                            }
                        }
                    } else {
                        if (!try_build_fastcall_arguments(function, registers, fastcall_instruction, fastcall_pc, arguments, fastcall_registers_to_free)) {
                            const int num_args = instruction.b() > 0 ? instruction.b() : (registers.top - instruction.a()) + 1;
                            for (int slot = 1 + is_self(call_function); slot < num_args; ++slot) {
                                const int reg = instruction.a() + slot;
                                auto expression = registers.get_expression(reg);
                                if (expression) {
                                    arguments.push_back(expression);
                                    registers.free_register(reg, block);
                                }
                            }
                        }
                    }

                    if (!builtin.has_value())
                        registers.free_register(instruction.a(), block);

                    std::shared_ptr<Expression> call = std::make_shared<FunctionCall>(call_function, arguments);
                    const auto call_function_value = call_function ? call_function->get_value() : nullptr;
                    auto literal = std::dynamic_pointer_cast<InterpolatedStringLiteral>(call_function_value);
                    if (literal) {
                        literal->arguments = arguments;
                        call = literal;
                    }

                    if (instruction.c() - 1 == 0)
                        block->add_statement(call, pc);
                    else
                        registers.load_register(instruction.a(), call, block, pc);

                    break;
                }
                case OpCode::MOVE: {
                    auto from_expression = registers.get_expression(instruction.b());
                    if (registers.is_empty(instruction.a()))
                        registers.load_register(instruction.a(), from_expression, block, pc);
                    else
                        block->add_statement(std::make_shared<Assignment>(registers.get_expression(instruction.a()), from_expression), pc);
                    break;
                }
                case OpCode::LOADNIL: {
                    registers.load_register(instruction.a(), std::make_shared<NilLiteral>(), block, pc);
                    break;
                }
                case OpCode::LOADB: {
                    registers.load_register(instruction.a(), std::make_shared<BooleanLiteral>(instruction.b() == 1), block, pc);
                    break;
                }
                case OpCode::ADD:
                case OpCode::SUB:
                case OpCode::MUL:
                case OpCode::DIV:
                case OpCode::IDIV:
                case OpCode::MOD:
                case OpCode::POW:
                case OpCode::AND:
                case OpCode::OR:
                case OpCode::ADDK:
                case OpCode::SUBK:
                case OpCode::SUBRK:
                case OpCode::MULK:
                case OpCode::DIVK:
                case OpCode::DIVRK:
                case OpCode::IDIVK:
                case OpCode::MODK:
                case OpCode::POWK:
                case OpCode::ANDK:
                case OpCode::ORK: {
                    const bool reverse_constant = properties.code == OpCode::SUBRK || properties.code == OpCode::DIVRK;
                    const bool constant_right = properties.code == OpCode::ADDK || properties.code == OpCode::SUBK || properties.code == OpCode::MULK
                        || properties.code == OpCode::DIVK || properties.code == OpCode::IDIVK || properties.code == OpCode::MODK
                        || properties.code == OpCode::POWK || properties.code == OpCode::ANDK || properties.code == OpCode::ORK;
                    const bool constant_left = reverse_constant;

                    std::shared_ptr<Expression> left = constant_left
                        ? constant_to_expression(function->constants[static_cast<std::size_t>(instruction.b())])
                        : registers.get_expression(instruction.b());
                    std::shared_ptr<Expression> right = constant_right
                        ? constant_to_expression(function->constants[static_cast<std::size_t>(instruction.c())])
                        : constant_left ? registers.get_expression(instruction.c()) : registers.get_expression(instruction.c());

                    auto operation = BinaryExpression::get_binary_operation(properties.code);
                    const int left_precedence = BinaryExpression::get_binary_operation_precedence(left);
                    const int right_precedence = BinaryExpression::get_binary_operation_precedence(right);
                    const int current_precedence = BinaryExpression::get_binary_operation_precedence(operation);

                    if (left_precedence < current_precedence && left_precedence > 0)
                        left = std::make_shared<ExpressionGroup>(left);
                    if (right_precedence < current_precedence && right_precedence > 0)
                        right = std::make_shared<ExpressionGroup>(right);

                    registers.load_register(instruction.a(), std::make_shared<BinaryExpression>(left, operation, right), block, pc);
                    break;
                }
                case OpCode::CONCAT: {
                    registers.load_register(instruction.a(), build_concat(registers, instruction.b(), instruction.c()), block, pc);
                    break;
                }
                case OpCode::NOT:
                case OpCode::LENGTH:
                case OpCode::MINUS: {
                    registers.load_register(instruction.a(), registers.get_expression(instruction.b()), block, pc);
                    break;
                }
                case OpCode::SETTABLEKS:
                case OpCode::SETUDATAKS: {
                    const Instruction aux_instruction = function->instructions[static_cast<std::size_t>(++pc)];
                    const bool uses_udata_aux = properties.code == OpCode::SETUDATAKS;
                    auto target = std::dynamic_pointer_cast<StringConstant>(uses_udata_aux
                        ? function->constants[static_cast<std::size_t>(aux_instruction.value() & 0xffffu)]
                        : function->get_constant(static_cast<std::size_t>(pc)));
                    auto table = registers.get_expression(instruction.b(), false);

                    if (!table) {
                        auto decleration = registers.get_decleration(instruction.b());
                        if (decleration)
                            table = std::make_shared<LocalExpression>(nullptr, decleration);
                    }

                    if (!table)
                        break;

                    std::shared_ptr<Expression> table_value;
                    if (auto local_table = std::dynamic_pointer_cast<LocalExpression>(table))
                        table_value = local_table->expression;
                    else
                        table_value = table->get_value();

                    auto table_literal = std::dynamic_pointer_cast<TableLiteral>(table_value);
                    if (options_.inline_table_definitions && table_literal) {
                        if (auto referenced_table = std::dynamic_pointer_cast<LocalExpression>(table)) {
                            if (referenced_table->decleration && referenced_table->decleration->referenced == 1)
                                table_value = registers.get_ref_expression_value(instruction.b());
                        }

                        table_literal = std::dynamic_pointer_cast<TableLiteral>(table_value);
                        if (table_literal && table_literal->max_entries > static_cast<int>(table_literal->entries.size())) {
                            table_literal->add_entry({ get_constant_as_global(target), registers.get_expression(instruction.a()) });
                            break;
                        }
                    }

                    block->add_statement(
                        std::make_shared<Assignment>(
                            std::make_shared<NameIndex>(table, target ? target->value() : std::string{}),
                            registers.get_expression(instruction.a())),
                        pc);
                    break;
                }
                case OpCode::SETTABLE: {
                    auto expression = registers.get_ref_expression_value(instruction.c());
                    if (!expression)
                        expression = registers.get_expression(instruction.c(), false);

                    auto value = registers.get_expression(instruction.a());
                    auto table = registers.get_expression(instruction.b(), false);

                    if (!table) {
                        auto decleration = registers.get_decleration(instruction.b());
                        if (decleration)
                            table = std::make_shared<LocalExpression>(nullptr, decleration);
                    }

                    if (!table)
                        break;

                    std::shared_ptr<Expression> table_value;
                    if (auto local_table = std::dynamic_pointer_cast<LocalExpression>(table))
                        table_value = local_table->expression;
                    else
                        table_value = table->get_value();

                    auto table_literal = std::dynamic_pointer_cast<TableLiteral>(table_value);
                    if (options_.inline_table_definitions && table_literal) {
                        if (table_literal->max_entries > static_cast<int>(table_literal->entries.size())) {
                            table_literal->add_entry({ expression, value });
                            break;
                        }
                    }

                    if (!expression)
                        expression = std::make_shared<NilLiteral>();

                    block->add_statement(
                        std::make_shared<Assignment>(
                            std::make_shared<ExpressionIndex>(table, expression),
                            value),
                        pc);
                    break;
                }
                case OpCode::SETTABLEN: {
                    auto index = std::make_shared<ExpressionIndex>(
                        registers.get_expression(instruction.b()),
                        std::make_shared<NumberLiteral>(instruction.c() + 1));
                    block->add_statement(std::make_shared<Assignment>(index, registers.get_expression(instruction.a())), pc);
                    break;
                }
                case OpCode::NEWTABLE: {
                    const int array_size = static_cast<int>(function->instructions[static_cast<std::size_t>(++pc)].value());
                    const int hash_size = instruction.b() == 0 ? 0 : (1 << (instruction.b() - 1));

                    std::shared_ptr<TableLiteral> expression;
                    if (array_size > 0)
                        expression = std::make_shared<TableLiteral>(array_size, true);
                    else
                        expression = std::make_shared<TableLiteral>(hash_size, false);

                    if (options_.inline_table_definitions && hash_size > 0)
                        expression->max_entries = hash_size;

                    registers.load_register(instruction.a(), expression, block, pc);
                    break;
                }
                case OpCode::SETLIST: {
                    auto table_literal = std::dynamic_pointer_cast<TableLiteral>(registers.get_expression_value(instruction.a()));
                    if (table_literal) {
                        for (int slot = 0; slot < instruction.c() - 1; ++slot)
                            table_literal->add_entry({ nullptr, registers.get_ref_expression_value(slot + instruction.b()) });
                    }

                    ++pc;
                    break;
                }
                case OpCode::DUPTABLE: {
                    auto target = std::dynamic_pointer_cast<TableConstant>(function->constants[static_cast<std::size_t>(instruction.d())]);
                    auto table_literal = std::make_shared<TableLiteral>(target ? static_cast<int>(target->value().size()) : 0, false);
                    if (options_.inline_table_definitions && target)
                        table_literal->max_entries = static_cast<int>(target->value().size());

                    if (target) {
                        for (const auto& entry : target->value()) {
                            if (!entry.value)
                                continue;

                            table_literal->add_entry({ constant_to_expression(entry.key), constant_to_expression(entry.value) });
                        }
                    }

                    registers.load_register(instruction.a(), table_literal, block, pc);
                    break;
                }
                case OpCode::GETVARARGS: {
                    const int count = instruction.b() - 1;
                    if (count > 0) {
                        auto expressions = std::make_shared<ExpressionList>(count);
                        for (int i = 0; i < count; ++i) {
                            const int reg = instruction.a() + i;
                            expressions->append(registers.load_temp_register(reg, std::make_shared<Vararg>(), block, Decleration::DeclerationType::Local));
                            registers.get_decleration_dict()[reg]->referenced = 2;
                        }
                        block->add_statement(std::make_shared<LocalAssignment>(expressions, std::make_shared<Vararg>()), pc);
                    } else {
                        registers.load_register(instruction.a(), std::make_shared<Vararg>(), block, pc);
                    }
                    break;
                }
                case OpCode::JUMP:
                case OpCode::JUMPBACK: {
                    if (instruction.d() > 0)
                        pc += instruction.d();
                    break;
                }
                case OpCode::JUMPX: {
                    if (instruction.e() > 0)
                        pc += instruction.e();
                    break;
                }
                case OpCode::JUMPIF:
                case OpCode::JUMPIFNOT:
                case OpCode::JUMPIFEQ:
                case OpCode::JUMPIFNOTEQ:
                case OpCode::JUMPIFNOTLT:
                case OpCode::JUMPIFLT:
                case OpCode::JUMPIFNOTLE:
                case OpCode::JUMPIFLE:
                case OpCode::JUMPXEQKNIL:
                case OpCode::JUMPXEQKB:
                case OpCode::JUMPXEQKN:
                case OpCode::JUMPXEQKS: {
                    bool aux_used = false;
                    std::shared_ptr<Expression> condition;
                    try {
                        condition = get_condition(
                            registers,
                            instruction,
                            function->instructions[static_cast<std::size_t>(pc + 1)],
                            function->constants,
                            aux_used);
                    } catch (const std::exception& ex) {
                        throw DecompilerException(
                            Stage::Lifter,
                            "Failed to lift condition in function " + std::to_string(function->id) + " (" + function->debug_name
                                + ") at pc " + std::to_string(pc) + ": err=" + ex.what());
                    }

                    const int body_start_pc = aux_used ? pc + 2 : pc + 1;
                    const int branch_stop_pc = pc + instruction.d() + 1;

                    Instruction next_instruction = body_start_pc < static_cast<int>(function->instructions.size())
                        ? function->instructions[static_cast<std::size_t>(body_start_pc)]
                        : Instruction{};

                    if (body_start_pc < static_cast<int>(function->instructions.size()) && next_instruction.code() == OpCode::JUMPBACK) {
                        condition = invert_condition(condition);
                        auto body = std::make_shared<Block>();

                        for (int i = pc + next_instruction.d(); i < pc + 1; ++i) {
                            auto it = block->pc_map.find(i);
                            if (it != block->pc_map.end()) {
                                auto stmt = it->second;
                                block->statements.erase(std::remove(block->statements.begin(), block->statements.end(), stmt), block->statements.end());
                                block->pc_map.erase(it);
                                body->add_statement(stmt, i);
                            }
                        }

                        registers.free_registers(body);
                        block->add_statement(std::make_shared<RepeatUntil>(condition, body), pc);
                        break;
                    }

                    Registers new_registers(registers);
                    std::shared_ptr<Statement> statement =
                        std::make_shared<IfElse>(condition, lift_block(function, new_registers, body_start_pc, branch_stop_pc));

                    pc += instruction.d();

                    const int branch_tail_pc = get_last_executable_instruction_pc(function, body_start_pc, branch_stop_pc);
                    if (branch_tail_pc >= 0) {
                        next_instruction = function->instructions[static_cast<std::size_t>(branch_tail_pc)];

                        switch (next_instruction.code()) {
                        case OpCode::JUMP: {
                            auto if_else = std::dynamic_pointer_cast<IfElse>(statement);
                            Registers else_registers(registers);
                            const int branch_tail_end = branch_tail_pc + next_instruction.d();
                            if_else->else_body = lift_block(function, else_registers, branch_tail_pc + 1, branch_tail_end + 1);
                            pc = branch_tail_end;

                            auto else_block = std::dynamic_pointer_cast<Block>(if_else->else_body);
                            if (else_block && else_block->statements.size() == 1) {
                                auto nested_if = std::dynamic_pointer_cast<IfElse>(else_block->statements[0]);
                                if (nested_if)
                                    if_else->else_body = nested_if;
                            }
                            break;
                        }
                        case OpCode::JUMPBACK: {
                            auto if_else = std::dynamic_pointer_cast<IfElse>(statement);
                            statement = std::make_shared<WhileLoop>(if_else->condition, if_else->if_body);
                            break;
                        }
                        default:
                            break;
                        }
                    }

                    if ((properties.code == OpCode::JUMPIF || properties.code == OpCode::JUMPIFNOT) && std::dynamic_pointer_cast<IfElse>(statement)) {
                        const std::uint8_t reg = instruction.a();
                        auto if_else = std::dynamic_pointer_cast<IfElse>(statement);

                        if (if_else->if_body->statements.size() == 1) {
                            auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(if_else->if_body->statements.front());
                            if (local_assignment) {
                                auto expression = std::dynamic_pointer_cast<LocalExpression>(local_assignment->expression);
                                auto unary_condition = std::dynamic_pointer_cast<UnaryExpression>(if_else->condition);

                                if (expression && expression->decleration && expression->decleration->reg == reg) {
                                    std::shared_ptr<Expression> left = unary_condition ? unary_condition->expression : if_else->condition;
                                    std::shared_ptr<Expression> right = expression->expression;
                                    const auto operation = unary_condition ? BinaryExpression::BinaryOperation::Or : BinaryExpression::BinaryOperation::And;
                                    registers.load_register(reg, std::make_shared<BinaryExpression>(left, operation, right), block, pc);
                                    break;
                                }
                            }
                        }
                    }

                    block->add_statement(statement, pc);
                    break;
                }
                case OpCode::NEWCLOSURE:
                case OpCode::DUPCLOSURE: {
                    const int function_id = properties.code == OpCode::DUPCLOSURE
                        ? std::dynamic_pointer_cast<ClosureConstant>(function->constants[static_cast<std::size_t>(instruction.d())])->value()
                        : instruction.d();

                    const auto new_function = properties.code == OpCode::DUPCLOSURE
                        ? function->global_functions->at(static_cast<std::size_t>(function_id))
                        : function->get_function(static_cast<std::size_t>(function_id));
                    Registers new_registers = create_registers(new_function);

                    while (static_cast<int>(new_function->upvalues.size()) < new_function->max_upvalues) {
                        const Instruction capture = function->instructions[static_cast<std::size_t>(++pc)];
                        const OpProperties capture_properties = capture.properties();
                        const auto capture_type = static_cast<CaptureType>(capture.a());

                        if (capture_properties.code != OpCode::CAPTURE)
                            throw DecompilerException(Stage::Lifter, "Expected capture instruction following NEWCLOSURE/DUPCLOSURE");

                        std::shared_ptr<LocalExpression> expression;
                        switch (capture_type) {
                        case CaptureType::Reference:
                            if (properties.code == OpCode::DUPCLOSURE)
                                throw DecompilerException(Stage::Lifter, "Invalid reference capture type when duplicating closure");
                            [[fallthrough]];
                        case CaptureType::Value: {
                            const auto type = options_.rename_upvalues ? Decleration::DeclerationType::Upvalue : Decleration::DeclerationType::Local;
                            expression = std::dynamic_pointer_cast<LocalExpression>(registers.get_expression(capture.b()));
                            if (!expression)
                                expression = registers.load_temp_register(capture.b(), std::make_shared<NilLiteral>(), block, type);
                            expression->decleration->type = type;
                            break;
                        }
                        case CaptureType::Upvalue:
                            expression = capture.b() < function->upvalues.size() ? function->upvalues[static_cast<std::size_t>(capture.b())] : nullptr;
                            if (!expression)
                                throw DecompilerException(Stage::Lifter, "Missing captured upvalue " + std::to_string(capture.b()));
                            break;
                        default:
                            throw DecompilerException(Stage::Lifter, "Unknown capture type " + std::to_string(capture.a()));
                        }

                        expression->decleration->referenced += 1;
                        new_function->upvalues.push_back(expression);
                    }

                    const auto closure_arguments = new_registers.get_argument_declerations(new_function->parameters);
                    const auto closure_upvalues = collect_upvalue_names(new_function);
                    auto closure_body = lift_block(new_function, new_registers);

                    registers.load_register(
                        instruction.a(),
                        std::make_shared<Closure>(
                            std::move(closure_arguments),
                            new_function->is_vararg,
                            std::move(closure_body),
                            function_id,
                            std::move(closure_upvalues),
                            new_function->line_info),
                        block,
                        pc);
                    break;
                }
                case OpCode::GETUPVAL: {
                    auto expression = function->upvalues[static_cast<std::size_t>(instruction.b())];
                    registers.load_register(instruction.a(), expression, block, pc, expression->decleration->type);
                    break;
                }
                case OpCode::SETUPVAL: {
                    if (instruction.b() < function->upvalues.size()) {
                        auto target = function->upvalues[static_cast<std::size_t>(instruction.b())];
                        block->add_statement(std::make_shared<Assignment>(target, registers.get_expression(instruction.a())), pc);
                    }
                    break;
                }
                case OpCode::CLOSEUPVALS:
                    break;
                case OpCode::RETURN: {
                    std::vector<std::shared_ptr<Expression>> expressions;
                    const int num_args = instruction.b() > 0 ? instruction.b() - 1 : registers.top - instruction.a() + 1;
                    for (int slot = 0; slot < num_args; ++slot)
                        expressions.push_back(registers.get_expression(instruction.a() + slot));

                    if (pc + 1 < static_cast<int>(function->instructions.size()) || !expressions.empty())
                        block->add_statement(std::make_shared<Return>(expressions), pc);
                    break;
                }
                case OpCode::FORNPREP: {
                    auto limit = registers.get_expression(instruction.a());
                    auto step = registers.get_expression(instruction.a() + 1);
                    auto index = std::dynamic_pointer_cast<LocalExpression>(registers.get_expression(instruction.a() + 2));

                    for (auto it = block->statements.begin(); it != block->statements.end(); ++it) {
                        auto local_assignment = std::dynamic_pointer_cast<LocalAssignment>(*it);
                        auto local_expression = local_assignment ? std::dynamic_pointer_cast<LocalExpression>(local_assignment->expression) : nullptr;
                        if (local_expression && index && local_expression->decleration && index->decleration
                            && local_expression->decleration->id == index->decleration->id) {
                            block->statements.erase(it);
                            break;
                        }
                    }

                    auto assignment = std::make_shared<Assignment>(
                        std::make_shared<Global>(index->decleration->name()),
                        index->get_value());
                    const int body_start_pc = pc + 1;
                    const int body_stop_pc = pc + instruction.d();
                    auto body = lift_block(function, registers, body_start_pc, body_stop_pc);
                    pc = body_stop_pc;
                    block->add_statement(std::make_shared<ForLoopNumeric>(assignment, limit, step, body), pc);
                    break;
                }
                case OpCode::FORGPREP:
                case OpCode::FORGPREP_INEXT:
                case OpCode::FORGPREP_NEXT: {
                    std::vector<std::shared_ptr<Decleration>> variables;
                    auto values = std::make_shared<ExpressionList>(3);

                    for (int reg = instruction.a(); reg < instruction.a() + 3; ++reg) {
                        auto expression = registers.get_expression(reg);
                        auto value_expr = expression ? expression->get_value() : nullptr;
                        if (value_expr && std::dynamic_pointer_cast<NilLiteral>(value_expr))
                            values->append(std::make_shared<NilLiteral>());
                        else
                            values->append(expression);
                    }

                    const auto loop_instruction = function->instructions[static_cast<std::size_t>(pc + instruction.d() + 1)];
                    if (loop_instruction.code() != OpCode::FORGLOOP)
                        throw DecompilerException(Stage::Lifter, "Expected FORGLOOP following for loop body");

                    const auto var_count = properties.code == OpCode::FORGPREP_INEXT
                        ? 2
                        : static_cast<int>(function->instructions[static_cast<std::size_t>(pc + instruction.d() + 2)].value());

                    for (int count = 1; count <= var_count; ++count) {
                        const int reg = count + 2 + instruction.a();
                        registers.load_temp_register(reg, std::make_shared<NilLiteral>(), block, Decleration::DeclerationType::Local);
                        variables.push_back(registers.get_decleration(reg));
                    }

                    const int body_start_pc = pc + 1;
                    const int body_stop_pc = pc + instruction.d() + 1;
                    auto body = lift_block(function, registers, body_start_pc, body_stop_pc);
                    pc += instruction.d();
                    block->add_statement(std::make_shared<ForLoopGeneric>(variables, values, body), pc);
                    pc += 2;
                    break;
                }
                case OpCode::PREPVARARGS:
                    break;
                default:
                    if (properties.has_aux)
                        ++pc;
                    break;
                }
            } catch (const DecompilerException&) {
                throw;
            } catch (const std::exception& ex) {
                throw DecompilerException(
                    Stage::Lifter,
                    "Failed to lift function " + std::to_string(function->id) + " (" + function->debug_name + ") at pc "
                        + std::to_string(pc) + ": op=" + std::string(opcode_name(properties.code)) + ", err=" + ex.what());
            }
        }

        registers.free_registers(block);
        return block;
    }

    int Lifter::is_self(const std::shared_ptr<Expression>& expression)
    {
        const auto value = expression ? expression->get_value() : nullptr;
        auto name_index = std::dynamic_pointer_cast<NameIndex>(value);
        return name_index && name_index->is_self ? 1 : 0;
    }

    bool Lifter::try_build_fastcall_arguments(const std::shared_ptr<Function>& function,
                                              Registers& registers,
                                              const Instruction& fastcall_instruction,
                                              int fastcall_pc,
                                              std::vector<std::shared_ptr<Expression>>& arguments,
                                              std::vector<int>& registers_to_free)
    {
        switch (fastcall_instruction.properties().code) {
        case OpCode::FASTCALL1:
            add_fastcall_register_argument(registers, arguments, registers_to_free, fastcall_instruction.b());
            return true;
        case OpCode::FASTCALL2: {
            const Instruction aux = function->instructions[static_cast<std::size_t>(fastcall_pc + 1)];
            add_fastcall_register_argument(registers, arguments, registers_to_free, fastcall_instruction.b());
            add_fastcall_register_argument(registers, arguments, registers_to_free, static_cast<int>(aux.value() & 0xffu));
            return true;
        }
        case OpCode::FASTCALL2K: {
            const Instruction aux = function->instructions[static_cast<std::size_t>(fastcall_pc + 1)];
            const int constant_index = static_cast<int>(aux.value() & 0xffffffu);
            add_fastcall_register_argument(registers, arguments, registers_to_free, fastcall_instruction.b());
            if (constant_index < 0 || constant_index >= static_cast<int>(function->constants.size()))
                return false;
            arguments.push_back(constant_to_expression(function->constants[static_cast<std::size_t>(constant_index)]));
            return true;
        }
        case OpCode::FASTCALL3: {
            const Instruction aux = function->instructions[static_cast<std::size_t>(fastcall_pc + 1)];
            add_fastcall_register_argument(registers, arguments, registers_to_free, fastcall_instruction.b());
            add_fastcall_register_argument(registers, arguments, registers_to_free, static_cast<int>(aux.value() & 0xffu));
            add_fastcall_register_argument(registers, arguments, registers_to_free, static_cast<int>((aux.value() >> 8U) & 0xffu));
            return true;
        }
        default:
            return false;
        }
    }

    void Lifter::add_fastcall_register_argument(Registers& registers,
                                                std::vector<std::shared_ptr<Expression>>& arguments,
                                                std::vector<int>& registers_to_free,
                                                int reg)
    {
        if (reg < 0)
            return;

        auto expression = registers.get_expression(reg);
        if (!expression) {
            auto decleration = registers.get_decleration(reg, false);
            if (decleration)
                expression = std::make_shared<LocalExpression>(nullptr, decleration);
        }

        if (!expression) {
            arguments.push_back(std::make_shared<NilLiteral>());
        } else {
            arguments.push_back(expression);
            registers_to_free.push_back(reg);
        }
    }

    int Lifter::get_last_executable_instruction_pc(const std::shared_ptr<Function>& function, int pc_start, int pc_stop)
    {
        if (pc_start >= pc_stop)
            return -1;

        int pc = pc_start;
        int last_pc = -1;
        while (pc < pc_stop && pc < static_cast<int>(function->instructions.size())) {
            last_pc = pc;
            const auto properties = function->instructions[static_cast<std::size_t>(pc)].properties();
            pc += properties.has_aux ? 2 : 1;
        }
        return last_pc;
    }

    std::shared_ptr<Expression> Lifter::build_concat(Registers& registers, int from, int to)
    {
        auto left = registers.get_expression(from);
        auto right = (from + 1) == to ? registers.get_expression(to) : build_concat(registers, from + 1, to);
        return std::make_shared<BinaryExpression>(left, BinaryExpression::BinaryOperation::Concat, right);
    }

    std::shared_ptr<Expression> Lifter::get_condition(Registers& registers,
                                                      const Instruction& instruction,
                                                      const Instruction& aux,
                                                      const std::vector<std::shared_ptr<Constant>>& constants,
                                                      bool& aux_used)
    {
        aux_used = false;
        const OpCode code = instruction.properties().code;

        if (code == OpCode::JUMPIF || code == OpCode::JUMPIFNOT) {
            return code == OpCode::JUMPIFNOT
                ? registers.get_expression(instruction.a())
                : std::make_shared<UnaryExpression>(registers.get_expression(instruction.a()), UnaryExpression::UnaryOperation::Not);
        }

        aux_used = true;

        BinaryExpression::BinaryOperation operation;
        if (code == OpCode::JUMPXEQKNIL || code == OpCode::JUMPXEQKB || code == OpCode::JUMPXEQKN || code == OpCode::JUMPXEQKS) {
            operation = (aux.value() & 0x80000000u) != 0
                ? BinaryExpression::BinaryOperation::CompareNe
                : BinaryExpression::BinaryOperation::CompareEq;
        } else {
            operation = BinaryExpression::get_binary_operation(code);
        }

        if (operation == BinaryExpression::BinaryOperation::CompareGt || operation == BinaryExpression::BinaryOperation::CompareGe)
            return std::make_shared<BinaryExpression>(registers.get_expression(static_cast<int>(aux.value())), operation, registers.get_expression(instruction.a()));

        std::shared_ptr<Expression> right;
        if (code == OpCode::JUMPXEQKN || code == OpCode::JUMPXEQKS || code == OpCode::JUMPXEQKNIL || code == OpCode::JUMPXEQKB) {
            switch (code) {
            case OpCode::JUMPXEQKN:
            case OpCode::JUMPXEQKS:
                right = constant_to_expression(constants[static_cast<std::size_t>(aux.value() & 0xffffffu)]);
                break;
            case OpCode::JUMPXEQKNIL:
                right = std::make_shared<NilLiteral>();
                break;
            case OpCode::JUMPXEQKB:
                right = std::make_shared<BooleanLiteral>((aux.value() & 0x1) != 0);
                break;
            default:
                right = std::make_shared<NilLiteral>();
                break;
            }
        } else {
            right = registers.get_expression(static_cast<int>(aux.value()));
        }

        return std::make_shared<BinaryExpression>(registers.get_expression(instruction.a()), operation, right);
    }

    std::shared_ptr<Expression> Lifter::invert_condition(const std::shared_ptr<Expression>& expression)
    {
        auto unary = std::dynamic_pointer_cast<UnaryExpression>(expression);
        if (unary && unary->operation == UnaryExpression::UnaryOperation::Not)
            return unary->expression;

        return std::make_shared<UnaryExpression>(expression, UnaryExpression::UnaryOperation::Not);
    }

    Registers Lifter::create_registers(const std::shared_ptr<Function>& function)
    {
        auto declerations = load_declerations(function);
        auto expressions = load_expressions(declerations);
        return Registers(*function, std::move(declerations), std::move(expressions), options_);
    }

    std::unordered_map<int, std::shared_ptr<Decleration>> Lifter::load_declerations(const std::shared_ptr<Function>& function)
    {
        std::unordered_map<int, std::shared_ptr<Decleration>> declerations;

        if (function->debug_info.has_value()) {
            for (const auto& variable : function->debug_info->locals)
                declerations[variable.slot] = std::make_shared<Decleration>(variable);
        } else {
            for (int slot = 0; slot < function->parameters; ++slot)
                declerations[slot] = std::make_shared<Decleration>(slot, "arg" + std::to_string(slot + 1), 0);
        }

        return declerations;
    }

    std::unordered_map<int, std::shared_ptr<Expression>> Lifter::load_expressions(
        const std::unordered_map<int, std::shared_ptr<Decleration>>& declerations)
    {
        std::unordered_map<int, std::shared_ptr<Expression>> expressions;
        for (const auto& [reg, decleration] : declerations)
            expressions[reg] = std::make_shared<LocalExpression>(nullptr, decleration);
        return expressions;
    }

    std::shared_ptr<Expression> Lifter::constant_to_expression(const std::shared_ptr<Constant>& constant)
    {
        if (auto string_constant = std::dynamic_pointer_cast<StringConstant>(constant))
            return std::make_shared<StringLiteral>(string_constant->value());

        if (auto number_constant = std::dynamic_pointer_cast<NumberConstant>(constant))
            return std::make_shared<NumberLiteral>(number_constant->value());

        if (auto integer_constant = std::dynamic_pointer_cast<IntegerConstant>(constant))
            return std::make_shared<IntegerLiteral>(integer_constant->value());

        if (auto vector_constant = std::dynamic_pointer_cast<VectorConstant>(constant))
            return std::make_shared<VectorLiteral>(vector_constant->value());

        if (auto bool_constant = std::dynamic_pointer_cast<BoolConstant>(constant))
            return std::make_shared<BooleanLiteral>(bool_constant->value());

        if (std::dynamic_pointer_cast<NilConstant>(constant))
            return std::make_shared<NilLiteral>();

        if (auto import_constant = std::dynamic_pointer_cast<ImportConstant>(constant)) {
            std::vector<std::string> names;
            names.reserve(import_constant->value().size());
            for (const auto& string_constant : import_constant->value())
                names.push_back(string_constant->value());
            return std::make_shared<Global>(names);
        }

        if (auto table = std::dynamic_pointer_cast<TableConstant>(constant)) {
            auto literal = std::make_shared<TableLiteral>(static_cast<int>(table->value().size()), false);
            literal->max_entries = static_cast<int>(table->value().size());
            for (const auto& entry : table->value()) {
                if (!entry.value)
                    continue;
                literal->add_entry({ constant_to_expression(entry.key), constant_to_expression(entry.value) });
            }
            return literal;
        }

        throw DecompilerException(Stage::Lifter, "unexpected constant passed to 'ConstantToExpression'");
    }

    std::shared_ptr<Expression> Lifter::get_constant_as_global(const std::shared_ptr<Constant>& constant)
    {
        auto expression = constant_to_expression(constant);
        auto string_literal = std::dynamic_pointer_cast<StringLiteral>(expression);
        if (string_literal)
            return std::make_shared<Global>(string_literal->value());

        if (constant->type() != ConstantType::Import)
            throw DecompilerException(Stage::Lifter, "unable to get Import from constant of unexpected type");

        return expression;
    }

    std::vector<std::string> Lifter::collect_upvalue_names(const std::shared_ptr<Function>& function)
    {
        std::vector<std::string> names;

        if (function->debug_info.has_value() && !function->debug_info->upvalues.empty()) {
            for (std::size_t i = 0; i < function->debug_info->upvalues.size(); ++i) {
                std::string name = function->debug_info->upvalues[i];
                if (name.empty())
                    name = "upval" + std::to_string(i);
                names.push_back(name);
            }
        } else {
            for (std::size_t i = 0; i < function->upvalues.size(); ++i)
                names.push_back("upval" + std::to_string(i));
        }

        return names;
    }
}
