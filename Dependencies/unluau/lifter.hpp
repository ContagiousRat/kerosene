#pragma once

#include "unluau.hpp"

#include <map>
#include <ostream>
#include <unordered_map>

namespace unluau_native
{
    class Output
    {
    public:
        explicit Output(std::ostream& writer);

        int indentation_level() const noexcept;
        void set_indentation_level(int value) noexcept;
        int position() const noexcept;

        void indent();
        void unindent();
        void write(const std::string& value);
        void write_line(const std::string& value = {});
        void flush();

    private:
        void move_cursor();

        std::ostream& writer_;
        int indentation_level_ = 0;
        int position_ = 0;
    };

    class Decleration
    {
    public:
        enum class DeclerationType
        {
            Local,
            Closure,
            Upvalue,
        };

        static int local_id_counter;
        static int closure_id_counter;
        static int upvalue_id_counter;

        Decleration(const LocalVariable& local_variable);
        Decleration(int reg, int loc, DeclerationType type);
        Decleration(int reg, std::string n, int loc);
        Decleration(int reg, std::string n, int loc, DeclerationType type);

        static void reset_counters();

        std::string name() const;

        int reg = 0;
        int location = 0;
        int referenced = 0;
        DeclerationType type = DeclerationType::Local;
        int id = 0;

    private:
        std::optional<std::string> name_;
    };

    class Expression : public std::enable_shared_from_this<Expression>
    {
    public:
        virtual ~Expression() = default;
        virtual void write(Output& output) const = 0;
        virtual std::vector<std::string> get_names() const;
        virtual std::shared_ptr<Expression> get_value();
    };

    class Statement
    {
    public:
        virtual ~Statement() = default;
        virtual void write(Output& output) const = 0;

        std::optional<std::string> comment;

        static void write_sequence(Output& output, const std::vector<std::shared_ptr<Statement>>& statements);
    };

    class Global final : public Expression
    {
    public:
        explicit Global(std::string value);
        explicit Global(const std::vector<std::string>& value);

        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;

        std::string value;
    };

    class NilLiteral final : public Expression
    {
    public:
        void write(Output& output) const override;
    };

    class BooleanLiteral final : public Expression
    {
    public:
        explicit BooleanLiteral(bool value);
        void write(Output& output) const override;
        bool value;
    };

    class NumberLiteral final : public Expression
    {
    public:
        explicit NumberLiteral(double value);
        void write(Output& output) const override;
        double value;
    };

    class IntegerLiteral final : public Expression
    {
    public:
        explicit IntegerLiteral(std::int64_t value);
        void write(Output& output) const override;
        std::int64_t value;
    };

    class StringLiteral : public Expression
    {
    public:
        explicit StringLiteral(std::string value);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;

        const std::string& value() const noexcept;

    protected:
        std::string value_;
    };

    class VectorLiteral final : public Expression
    {
    public:
        explicit VectorLiteral(std::vector<float> value);
        void write(Output& output) const override;
        std::vector<float> value;
    };

    class Vararg final : public Expression
    {
    public:
        void write(Output& output) const override;
    };

    class ExpressionGroup final : public Expression
    {
    public:
        explicit ExpressionGroup(std::shared_ptr<Expression> expression);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;
        std::shared_ptr<Expression> expression;
    };

    class UnaryExpression final : public Expression
    {
    public:
        enum class UnaryOperation
        {
            Not,
            Len,
            Minus,
        };

        UnaryExpression(std::shared_ptr<Expression> expression, UnaryOperation operation);
        void write(Output& output) const override;
        static std::string unary_operation_string(UnaryOperation operation);

        UnaryOperation operation;
        std::shared_ptr<Expression> expression;
    };

    class BinaryExpression final : public Expression
    {
    public:
        enum class BinaryOperation
        {
            Add,
            Subtract,
            Mulitply,
            Divide,
            FloorDivide,
            Modulus,
            Power,
            Concat,
            And,
            Or,
            CompareNe,
            CompareEq,
            CompareGe,
            CompareGt,
            CompareLe,
            CompareLt,
        };

        BinaryExpression(std::shared_ptr<Expression> left, BinaryOperation operation, std::shared_ptr<Expression> right);
        void write(Output& output) const override;

        static int get_binary_operation_precedence(const std::shared_ptr<Expression>& expression);
        static int get_binary_operation_precedence(BinaryOperation operation);
        static std::string binary_operation_char(BinaryOperation operation);
        static BinaryOperation get_binary_operation(OpCode code);

        BinaryOperation operation;
        std::shared_ptr<Expression> left;
        std::shared_ptr<Expression> right;
    };

    class LocalExpression final : public Expression
    {
    public:
        LocalExpression(std::shared_ptr<Expression> expression, std::shared_ptr<Decleration> decleration);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;
        std::shared_ptr<Expression> get_value() override;

        std::shared_ptr<Expression> expression;
        std::shared_ptr<Decleration> decleration;
    };

    class NameIndex final : public Expression
    {
    public:
        NameIndex(std::shared_ptr<Expression> expression, std::string name, bool is_self = false);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;

        std::shared_ptr<Expression> expression;
        std::string name;
        bool is_self = false;
    };

    class ExpressionIndex final : public Expression
    {
    public:
        ExpressionIndex(std::shared_ptr<Expression> expression, std::shared_ptr<Expression> index);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;

        std::shared_ptr<Expression> expression;
        std::shared_ptr<Expression> index;
    };

    class ExpressionList final : public Expression
    {
    public:
        explicit ExpressionList(int count = 0);
        void append(std::shared_ptr<Expression> expression);
        void write(Output& output) const override;

        std::vector<std::shared_ptr<Expression>> expressions;
    };

    class FunctionCall final : public Expression
    {
    public:
        FunctionCall(std::shared_ptr<Expression> function, std::vector<std::shared_ptr<Expression>> arguments);
        void write(Output& output) const override;
        std::vector<std::string> get_names() const override;

        std::shared_ptr<Expression> function;
        std::vector<std::shared_ptr<Expression>> arguments;
    };

    class InterpolatedStringLiteral final : public StringLiteral
    {
    public:
        InterpolatedStringLiteral(std::string value, std::vector<std::shared_ptr<Expression>> arguments);
        void write(Output& output) const override;
        std::vector<std::shared_ptr<Expression>> arguments;
    };

    class TableLiteral final : public Expression
    {
    public:
        struct Entry
        {
            std::shared_ptr<Expression> key;
            std::shared_ptr<Expression> value;
        };

        TableLiteral(int size, bool is_list);
        void add_entry(Entry entry);
        void write(Output& output) const override;

        std::vector<Entry> entries;
        bool is_list = false;
        bool is_dictionary = true;
        int max_entries = 0;
        bool force_inline = false;
    };

    class Assignment;

    class Closure final : public Expression
    {
    public:
        Closure(std::vector<std::shared_ptr<Decleration>> arguments,
                bool has_vararg,
                std::shared_ptr<Block> block,
                int function_id,
                std::vector<std::string> upvalues = {},
                std::optional<LineInfo> line_info = std::nullopt);

        void write(Output& output) const override;

        std::vector<std::shared_ptr<Decleration>> arguments;
        bool has_vararg = false;
        std::shared_ptr<Block> block;
        int function_id = 0;
        std::optional<LineInfo> line_info;
        std::vector<std::string> upvalues;
    };

    class StatementExpression final : public Statement
    {
    public:
        explicit StatementExpression(std::shared_ptr<Expression> expression);
        void write(Output& output) const override;
        std::shared_ptr<Expression> expression;
    };

    class Assignment : public Statement
    {
    public:
        Assignment(std::shared_ptr<Expression> variable, std::shared_ptr<Expression> value);
        void write(Output& output) const override;
        std::shared_ptr<Expression> variable;
        std::shared_ptr<Expression> value;
    };

    class LocalAssignment final : public Statement
    {
    public:
        explicit LocalAssignment(std::shared_ptr<LocalExpression> expression);
        LocalAssignment(std::shared_ptr<Expression> expression, std::shared_ptr<Expression> value);

        bool try_get_variable(std::shared_ptr<LocalExpression>& variable) const;
        bool try_get_variables(std::shared_ptr<ExpressionList>& variable) const;
        void write(Output& output) const override;

        std::shared_ptr<Expression> expression;
        std::shared_ptr<Expression> value;
    };

    class Return final : public Statement
    {
    public:
        explicit Return(std::vector<std::shared_ptr<Expression>> expressions = {});
        void write(Output& output) const override;
        std::vector<std::shared_ptr<Expression>> expressions;
    };

    class Block : public Statement
    {
    public:
        explicit Block(std::vector<std::shared_ptr<Statement>> statements = {});
        void write(Output& output) const override;
        void add_statement(const std::shared_ptr<Statement>& statement, int pc);
        void add_statement(const std::shared_ptr<Expression>& statement, int pc);

        std::vector<std::shared_ptr<Statement>> statements;
        std::unordered_map<int, std::shared_ptr<Statement>> pc_map;
    };

    class OuterBlock final : public Block
    {
    public:
        explicit OuterBlock(std::vector<std::shared_ptr<Statement>> statements = {});
        explicit OuterBlock(const std::shared_ptr<Block>& block);
        void write(Output& output) const override;
    };

    class IfElse final : public Statement
    {
    public:
        IfElse(std::shared_ptr<Expression> condition, std::shared_ptr<Block> if_body);
        void write(Output& output) const override;

        std::shared_ptr<Expression> condition;
        std::shared_ptr<Block> if_body;
        std::shared_ptr<Statement> else_body;
    };

    class WhileLoop final : public Statement
    {
    public:
        WhileLoop(std::shared_ptr<Expression> condition, std::shared_ptr<Block> body);
        void write(Output& output) const override;
        std::shared_ptr<Expression> condition;
        std::shared_ptr<Block> body;
    };

    class RepeatUntil final : public Statement
    {
    public:
        RepeatUntil(std::shared_ptr<Expression> condition, std::shared_ptr<Block> body);
        void write(Output& output) const override;
        std::shared_ptr<Expression> condition;
        std::shared_ptr<Block> body;
    };

    class ForLoopNumeric final : public Statement
    {
    public:
        ForLoopNumeric(std::shared_ptr<Assignment> variable,
                       std::shared_ptr<Expression> limit,
                       std::shared_ptr<Expression> step,
                       std::shared_ptr<Block> body);
        void write(Output& output) const override;

        std::shared_ptr<Assignment> variable;
        std::shared_ptr<Expression> limit;
        std::shared_ptr<Expression> step;
        std::shared_ptr<Block> body;
    };

    class ForLoopGeneric final : public Statement
    {
    public:
        ForLoopGeneric(std::vector<std::shared_ptr<Decleration>> variables,
                       std::shared_ptr<ExpressionList> values,
                       std::shared_ptr<Block> body);
        void write(Output& output) const override;

        std::vector<std::shared_ptr<Decleration>> variables;
        std::shared_ptr<ExpressionList> values;
        std::shared_ptr<Block> body;
    };

    enum class BuiltinFunction : std::uint8_t
    {
        NONE = 0,
        ASSERT,
        MATH_ABS, MATH_ACOS, MATH_ASIN, MATH_ATAN2, MATH_ATAN, MATH_CEIL, MATH_COSH, MATH_COS, MATH_DEG, MATH_EXP,
        MATH_FLOOR, MATH_FMOD, MATH_FREXP, MATH_LDEXP, MATH_LOG10, MATH_LOG, MATH_MAX, MATH_MIN, MATH_MODF, MATH_POW,
        MATH_RAD, MATH_SINH, MATH_SIN, MATH_SQRT, MATH_TANH, MATH_TAN,
        BIT32_ARSHIFT, BIT32_BAND, BIT32_BNOT, BIT32_BOR, BIT32_BXOR, BIT32_BTEST, BIT32_EXTRACT, BIT32_LROTATE,
        BIT32_LSHIFT, BIT32_REPLACE, BIT32_RROTATE, BIT32_RSHIFT,
        TYPE, STRING_BYTE, STRING_CHAR, STRING_LEN, TYPEOF, STRING_SUB, MATH_CLAMP, MATH_SIGN, MATH_ROUND, RAWSET,
        RAWGET, RAWEQUAL, TABLE_INSERT, TABLE_UNPACK, VECTOR, BIT32_COUNTLZ, BIT32_COUNTRZ, SELECT_VARARG, RAWLEN,
        BIT32_EXTRACTK, GETMETATABLE, SETMETATABLE, TONUMBER, TOSTRING, BIT32_BYTESWAP,
        BUFFER_READI8, BUFFER_READU8, BUFFER_WRITEU8, BUFFER_READI16, BUFFER_READU16, BUFFER_WRITEU16, BUFFER_READI32,
        BUFFER_READU32, BUFFER_WRITEU32, BUFFER_READF32, BUFFER_WRITEF32, BUFFER_READF64, BUFFER_WRITEF64,
    };

    class Builtin
    {
    public:
        BuiltinFunction function;
        std::shared_ptr<Expression> expression;

        static Builtin from_id(std::uint8_t id);

    private:
        Builtin(BuiltinFunction function, std::shared_ptr<Expression> expression);
    };

    class Registers;

    class Namer
    {
    public:
        explicit Namer(Registers& registers);

        std::shared_ptr<Decleration> create_decleration(int reg,
                                                        const std::shared_ptr<Expression>& expression,
                                                        const std::shared_ptr<Block>& block,
                                                        Decleration::DeclerationType type,
                                                        bool is_regular = true);
        void purify_variable_names();

    private:
        std::shared_ptr<Decleration> create_regular_decleration(int reg,
                                                                const std::shared_ptr<Expression>& expression,
                                                                const std::shared_ptr<Block>& block,
                                                                Decleration::DeclerationType type);
        std::shared_ptr<Decleration> create_named_decleration(int reg,
                                                              const std::shared_ptr<Expression>& expression,
                                                              const std::shared_ptr<Block>& block,
                                                              Decleration::DeclerationType type);
        std::optional<std::string> get_name(const std::shared_ptr<Expression>& expression);
        std::optional<std::string> try_get_friendly_name(const std::shared_ptr<NameIndex>& name_index);
        bool try_get_friendly_call_name(const std::shared_ptr<FunctionCall>& call, std::string& friendly_name);
        std::optional<std::string> get_string_argument(const std::shared_ptr<FunctionCall>& call, int index);
        std::string normalize_identifier(const std::string& value);
        std::string update_name(const std::string& name);

        Registers& registers_;
    };

    class Registers
    {
    public:
        int count = 0;
        int top = 0;
        bool reassign_occupied_registers = false;

        Registers(const Function& function,
                  std::unordered_map<int, std::shared_ptr<Decleration>> declerations,
                  std::unordered_map<int, std::shared_ptr<Expression>> expressions,
                  const DecompilerOptions& options);
        Registers(const Function& function, const DecompilerOptions& options);
        Registers(const Registers& registers);

        void load_register(int reg,
                           const std::shared_ptr<Expression>& expression,
                           const std::shared_ptr<Block>& block,
                           int pc,
                           Decleration::DeclerationType type = Decleration::DeclerationType::Local);
        std::shared_ptr<LocalExpression> load_temp_register(int reg,
                                                            const std::shared_ptr<Expression>& expression,
                                                            const std::shared_ptr<Block>& block,
                                                            Decleration::DeclerationType type);
        void free_registers(const std::shared_ptr<Block>& block);
        void free_register(int reg, const std::shared_ptr<Block>& block);
        void move_register(int from_register, int to_register);

        std::vector<std::shared_ptr<Decleration>> get_declerations() const;
        std::vector<std::shared_ptr<Decleration>> get_argument_declerations(int count) const;
        std::unordered_map<int, std::shared_ptr<Decleration>>& get_decleration_dict();
        std::shared_ptr<Decleration> get_decleration(int reg, bool reference = true);
        bool is_empty(int reg) const;
        void set_decleration(int reg, const std::shared_ptr<Decleration>& decleration);
        std::shared_ptr<Expression> get_expression(int reg, bool reference = true);
        std::shared_ptr<Expression> get_expression_value(int reg);
        std::shared_ptr<Expression> get_ref_expression_value(int reg);
        void set_expression(int reg, const std::shared_ptr<Expression>& expression);

    private:
        std::unordered_map<int, std::shared_ptr<Decleration>> declerations_;
        std::unordered_map<int, std::shared_ptr<Expression>> expressions_;
        const DecompilerOptions* options_ = nullptr;
        Namer namer_;
    };

    class Lifter
    {
    public:
        Lifter(const Chunk& chunk, const DecompilerOptions& options);

        std::shared_ptr<OuterBlock> lift_program();

    private:
        enum class CaptureType : std::uint8_t
        {
            Value,
            Reference,
            Upvalue,
        };

        std::shared_ptr<Block> lift_block(const std::shared_ptr<Function>& function,
                                          Registers& registers,
                                          int pc_start = 0,
                                          int pc_stop = -1);
        int is_self(const std::shared_ptr<Expression>& expression);
        bool try_build_fastcall_arguments(const std::shared_ptr<Function>& function,
                                          Registers& registers,
                                          const Instruction& fastcall_instruction,
                                          int fastcall_pc,
                                          std::vector<std::shared_ptr<Expression>>& arguments,
                                          std::vector<int>& registers_to_free);
        void add_fastcall_register_argument(Registers& registers,
                                            std::vector<std::shared_ptr<Expression>>& arguments,
                                            std::vector<int>& registers_to_free,
                                            int reg);
        int get_last_executable_instruction_pc(const std::shared_ptr<Function>& function, int pc_start, int pc_stop);
        std::shared_ptr<Expression> build_concat(Registers& registers, int from, int to);
        std::shared_ptr<Expression> get_condition(Registers& registers,
                                                  const Instruction& instruction,
                                                  const Instruction& aux,
                                                  const std::vector<std::shared_ptr<Constant>>& constants,
                                                  bool& aux_used);
        std::shared_ptr<Expression> invert_condition(const std::shared_ptr<Expression>& expression);
        Registers create_registers(const std::shared_ptr<Function>& function);
        std::unordered_map<int, std::shared_ptr<Decleration>> load_declerations(const std::shared_ptr<Function>& function);
        std::unordered_map<int, std::shared_ptr<Expression>> load_expressions(
            const std::unordered_map<int, std::shared_ptr<Decleration>>& declerations);
        std::shared_ptr<Expression> constant_to_expression(const std::shared_ptr<Constant>& constant);
        std::shared_ptr<Expression> get_constant_as_global(const std::shared_ptr<Constant>& constant);
        static std::vector<std::string> collect_upvalue_names(const std::shared_ptr<Function>& function);

        const Chunk& chunk_;
        const DecompilerOptions& options_;
    };
}
