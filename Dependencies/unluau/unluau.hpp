#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Windows headers define FASTCALL as a calling-convention macro, which
// collides with the OpCode::FASTCALL enumerator below.
#ifdef FASTCALL
#undef FASTCALL
#endif

namespace unluau_native
{
    class Output;
    class Expression;
    class Statement;
    class Block;
    class OuterBlock;
    class LocalExpression;

    enum class Stage
    {
        Deserializer,
        Lifter,
    };

    class DecompilerException final : public std::runtime_error
    {
    public:
        explicit DecompilerException(Stage stage, const std::string& message);

        Stage stage() const noexcept;

        static void assert_or_throw(bool condition, Stage stage, std::string_view message = "Assertion failed");

    private:
        Stage stage_;
    };

    enum class OpMode
    {
        iABC,
        iAD,
        iE,
        AUX,
        None,
    };

    enum class OpCode : std::uint8_t
    {
        NOP,
        BREAK,
        LOADNIL,
        LOADB,
        LOADN,
        LOADK,
        MOVE,
        GETGLOBAL,
        SETGLOBAL,
        GETUPVAL,
        SETUPVAL,
        CLOSEUPVALS,
        GETIMPORT,
        GETTABLE,
        SETTABLE,
        GETTABLEKS,
        SETTABLEKS,
        GETTABLEN,
        SETTABLEN,
        NEWCLOSURE,
        NAMECALL,
        CALL,
        RETURN,
        JUMP,
        JUMPBACK,
        JUMPIF,
        JUMPIFNOT,
        JUMPIFEQ,
        JUMPIFLE,
        JUMPIFLT,
        JUMPIFNOTEQ,
        JUMPIFNOTLE,
        JUMPIFNOTLT,
        ADD,
        SUB,
        MUL,
        DIV,
        MOD,
        POW,
        ADDK,
        SUBK,
        MULK,
        DIVK,
        MODK,
        POWK,
        AND,
        OR,
        ANDK,
        ORK,
        CONCAT,
        NOT,
        MINUS,
        LENGTH,
        NEWTABLE,
        DUPTABLE,
        SETLIST,
        FORNPREP,
        FORNLOOP,
        FORGLOOP,
        FORGPREP_INEXT,
        FASTCALL3,
        FORGPREP_NEXT,
        NATIVECALL,
        GETVARARGS,
        DUPCLOSURE,
        PREPVARARGS,
        LOADKX,
        JUMPX,
        FASTCALL,
        COVERAGE,
        CAPTURE,
        SUBRK,
        DIVRK,
        FASTCALL1,
        FASTCALL2,
        FASTCALL2K,
        FORGPREP,
        JUMPXEQKNIL,
        JUMPXEQKB,
        JUMPXEQKN,
        JUMPXEQKS,
        IDIV,
        IDIVK,
        GETUDATAKS,
        SETUDATAKS,
        NAMECALLUDATA,
        COUNT,
    };

    enum class OpCodeEncoding
    {
        None,
        Client,
        Studio,
    };

    struct OpProperties
    {
        OpCode code;
        OpMode mode;
        bool has_aux = false;
    };

    const OpProperties& get_op_properties(OpCode code);
    std::string_view opcode_name(OpCode code);
    std::string_view constant_type_name(std::uint8_t type_value);

    class Instruction
    {
    public:
        explicit Instruction(std::uint32_t value = 0, OpCodeEncoding encoding = OpCodeEncoding::None);

        std::uint32_t value() const noexcept;
        std::uint8_t a() const noexcept;
        std::uint8_t b() const noexcept;
        std::uint8_t c() const noexcept;
        std::int32_t d() const noexcept;
        std::int32_t e() const noexcept;
        OpCode code() const;
        const OpProperties& properties() const;

    private:
        std::uint32_t value_ = 0;
        OpCodeEncoding encoding_ = OpCodeEncoding::None;
    };

    class BytecodeReader
    {
    public:
        explicit BytecodeReader(std::vector<std::uint8_t> bytes);

        std::size_t length() const noexcept;
        std::size_t position() const noexcept;
        void set_position(std::size_t value);

        bool read_boolean();
        std::int16_t read_int16();
        std::uint16_t read_uint16();
        std::int32_t read_int32();
        std::uint32_t read_uint32();
        std::int32_t read_int32_compressed();
        std::uint32_t read_uint32_compressed();
        std::uint64_t read_uint64();
        std::uint64_t read_uint64_compressed();
        float read_single();
        double read_double();
        std::uint8_t read_byte();
        std::vector<std::uint8_t> read_bytes(std::size_t count);
        std::string read_ascii(std::size_t count);
        int peek() const;

    private:
        template <typename T>
        T read_pod();

        std::vector<std::uint8_t> bytes_;
        std::size_t position_ = 0;
    };

    struct LocalVariable
    {
        std::string name;
        std::int32_t start_pc = 0;
        std::int32_t end_pc = 0;
        std::uint8_t slot = 0;
    };

    struct DebugInfo
    {
        std::vector<LocalVariable> locals;
        std::vector<std::string> upvalues;

        std::string to_string() const;
    };

    struct LineInfo
    {
        std::uint8_t line_gap_log = 0;
        std::vector<std::uint8_t> line_info_list;
        std::vector<std::int32_t> abs_line_info_list;
    };

    enum class ConstantType
    {
        Nil,
        Bool,
        Number,
        String,
        Import,
        Table,
        Closure,
        Vector,
        TableWithConstants,
        Integer,
    };

    class Constant
    {
    public:
        explicit Constant(ConstantType type);
        virtual ~Constant() = default;

        ConstantType type() const noexcept;
        virtual std::string to_string() const = 0;

    private:
        ConstantType type_;
    };

    class NilConstant final : public Constant
    {
    public:
        NilConstant();
        std::string to_string() const override;
    };

    class BoolConstant final : public Constant
    {
    public:
        explicit BoolConstant(bool value);
        bool value() const noexcept;
        std::string to_string() const override;

    private:
        bool value_ = false;
    };

    class NumberConstant final : public Constant
    {
    public:
        explicit NumberConstant(double value);
        double value() const noexcept;
        std::string to_string() const override;

    private:
        double value_ = 0.0;
    };

    class IntegerConstant final : public Constant
    {
    public:
        explicit IntegerConstant(std::int64_t value);
        std::int64_t value() const noexcept;
        std::string to_string() const override;

    private:
        std::int64_t value_ = 0;
    };

    class VectorConstant final : public Constant
    {
    public:
        explicit VectorConstant(std::vector<float> value);
        const std::vector<float>& value() const noexcept;
        std::string to_string() const override;

    private:
        std::vector<float> value_;
    };

    class StringConstant final : public Constant
    {
    public:
        explicit StringConstant(std::string value);
        const std::string& value() const noexcept;
        std::string to_string() const override;

    private:
        std::string value_;
    };

    class ImportConstant final : public Constant
    {
    public:
        explicit ImportConstant(std::vector<std::shared_ptr<StringConstant>> names);
        const std::vector<std::shared_ptr<StringConstant>>& value() const noexcept;
        std::string to_string() const override;

    private:
        std::vector<std::shared_ptr<StringConstant>> value_;
    };

    struct TableConstantEntry
    {
        std::shared_ptr<Constant> key;
        std::shared_ptr<Constant> value;

        std::string to_string() const;
    };

    class TableConstant final : public Constant
    {
    public:
        TableConstant(std::vector<TableConstantEntry> entries, bool has_packed_values);
        const std::vector<TableConstantEntry>& value() const noexcept;
        std::string to_string() const override;

    private:
        std::vector<TableConstantEntry> value_;
    };

    class ClosureConstant final : public Constant
    {
    public:
        explicit ClosureConstant(std::int32_t index);
        std::int32_t value() const noexcept;
        std::string to_string() const override;

    private:
        std::int32_t value_ = 0;
    };

    struct Function;
    struct Chunk;

    struct Function
    {
        std::int32_t id = 0;
        std::uint8_t max_stack_size = 0;
        std::uint8_t parameters = 0;
        std::uint8_t max_upvalues = 0;
        std::vector<std::shared_ptr<LocalExpression>> upvalues;
        bool is_vararg = false;
        std::uint8_t flags = 0;
        std::vector<std::uint8_t> types;
        std::int32_t line_defined = 0;
        std::string debug_name;
        std::vector<std::shared_ptr<Constant>> constants;
        std::vector<Instruction> instructions;
        std::vector<std::int32_t> functions;
        std::optional<LineInfo> line_info;
        std::optional<DebugInfo> debug_info;
        const std::vector<std::shared_ptr<Function>>* global_functions = nullptr;

        std::shared_ptr<Function> get_function(std::size_t index) const;
        std::shared_ptr<Constant> get_constant(std::size_t pc) const;
        std::string to_string() const;
    };

    struct Chunk
    {
        std::vector<std::shared_ptr<Function>> functions;
        std::int32_t main_index = 0;

        std::string to_string() const;
    };

    class Deserializer
    {
    public:
        Deserializer(std::vector<std::uint8_t> bytes, OpCodeEncoding encoding);

        Chunk deserialize();

    private:
        std::vector<std::string> read_strings();
        std::string read_string(const std::vector<std::string>& strings);
        void read_userdata_type_map();
        std::vector<std::shared_ptr<Function>> read_function_prototypes(const std::vector<std::string>& strings);
        std::shared_ptr<Function> read_function(std::vector<std::shared_ptr<Function>>& functions, const std::vector<std::string>& strings);
        std::vector<Instruction> read_instructions();
        std::vector<std::shared_ptr<Constant>> read_constants(const std::vector<std::string>& strings);
        std::shared_ptr<Constant> read_constant(const std::vector<std::string>& strings, const std::vector<std::shared_ptr<Constant>>& constants);
        std::vector<std::int32_t> read_function_refs();
        std::optional<LineInfo> read_line_info(std::size_t instruction_count);
        std::optional<DebugInfo> read_debug_info(const std::vector<std::string>& strings);

        BytecodeReader reader_;
        std::uint8_t version_ = 0;
        std::uint8_t types_version_ = 0;
        OpCodeEncoding encoding_ = OpCodeEncoding::None;
    };

    struct DecompilerOptions
    {
        bool prefer_string_interpolation = true;
        bool variable_name_guessing = true;
        bool descriptive_comments = false;
        bool header_enabled = true;
        bool inline_table_definitions = false;
        bool rename_upvalues = true;
        std::string version;
        OpCodeEncoding encoding = OpCodeEncoding::None;
    };

    class Decompiler
    {
    public:
        Decompiler(std::vector<std::uint8_t> bytes, DecompilerOptions options);

        void decompile(std::ostream& output) const;
        std::string disassemble() const;
        const std::string& guid() const noexcept;

    private:
        DecompilerOptions options_;
        Chunk chunk_;
        std::string guid_;
    };

    bool read_file_bytes(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes, std::string& error);
    bool prepare_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                std::vector<std::uint8_t>& output,
                                std::string& error);
    bool decompile_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                  const DecompilerOptions& options,
                                  std::string& output,
                                  std::string& error);
    bool disassemble_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                    OpCodeEncoding encoding,
                                    std::string& output,
                                    std::string& error);
    bool try_decode_roblox_bytecode(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output, std::string& error);
}
