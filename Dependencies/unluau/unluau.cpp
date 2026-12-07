#include "unluau.hpp"
#include "lifter.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <random>
#include <optional>
#include <sstream>

extern "C"
{
    size_t ZSTD_decompress(void* dst, size_t dstCapacity, const void* src, size_t srcSize);
    unsigned ZSTD_isError(size_t result);
    const char* ZSTD_getErrorName(size_t result);
}

namespace unluau_native
{
    namespace
    {
        constexpr std::uint8_t k_min_version = 3;
        constexpr std::uint8_t k_max_version = 9;
        constexpr std::uint8_t k_min_type_version = 1;
        constexpr std::uint8_t k_max_type_version = 3;
        constexpr std::uint32_t k_xxh32_prime1 = 0x9E3779B1u;
        constexpr std::uint32_t k_xxh32_prime2 = 0x85EBCA77u;
        constexpr std::uint32_t k_xxh32_prime3 = 0xC2B2AE3Du;
        constexpr std::uint32_t k_xxh32_prime4 = 0x27D4EB2Fu;
        constexpr std::uint32_t k_xxh32_prime5 = 0x165667B1u;

        std::uint32_t rotl32(std::uint32_t value, int shift)
        {
            return (value << shift) | (value >> (32 - shift));
        }

        std::uint32_t read_u32_le(const std::uint8_t* data)
        {
            return static_cast<std::uint32_t>(data[0]) |
                (static_cast<std::uint32_t>(data[1]) << 8u) |
                (static_cast<std::uint32_t>(data[2]) << 16u) |
                (static_cast<std::uint32_t>(data[3]) << 24u);
        }

        std::uint32_t xxh32_round(std::uint32_t acc, std::uint32_t lane)
        {
            acc += lane * k_xxh32_prime2;
            acc = rotl32(acc, 13);
            acc *= k_xxh32_prime1;
            return acc;
        }

        std::uint32_t xxh32_hash(const std::uint8_t* data, std::size_t length, std::uint32_t seed)
        {
            const std::uint8_t* current = data;
            const std::uint8_t* end = data + length;
            std::uint32_t hash = 0;

            if (length >= 16) {
                std::uint32_t v1 = seed + k_xxh32_prime1 + k_xxh32_prime2;
                std::uint32_t v2 = seed + k_xxh32_prime2;
                std::uint32_t v3 = seed + 0;
                std::uint32_t v4 = seed - k_xxh32_prime1;

                const std::uint8_t* limit = end - 16;
                do {
                    v1 = xxh32_round(v1, read_u32_le(current)); current += 4;
                    v2 = xxh32_round(v2, read_u32_le(current)); current += 4;
                    v3 = xxh32_round(v3, read_u32_le(current)); current += 4;
                    v4 = xxh32_round(v4, read_u32_le(current)); current += 4;
                } while (current <= limit);

                hash = rotl32(v1, 1) + rotl32(v2, 7) + rotl32(v3, 12) + rotl32(v4, 18);
            }
            else {
                hash = seed + k_xxh32_prime5;
            }

            hash += static_cast<std::uint32_t>(length);

            while (current + 4 <= end) {
                hash += read_u32_le(current) * k_xxh32_prime3;
                hash = rotl32(hash, 17) * k_xxh32_prime4;
                current += 4;
            }

            while (current < end) {
                hash += static_cast<std::uint32_t>(*current) * k_xxh32_prime5;
                hash = rotl32(hash, 11) * k_xxh32_prime1;
                ++current;
            }

            hash ^= hash >> 15;
            hash *= k_xxh32_prime2;
            hash ^= hash >> 13;
            hash *= k_xxh32_prime3;
            hash ^= hash >> 16;
            return hash;
        }

        bool prepare_bytecode_bytes_internal(const std::vector<std::uint8_t>& input,
                                             std::vector<std::uint8_t>& output,
                                             std::string& error,
                                             bool& was_roblox_encoded)
        {
            error.clear();
            was_roblox_encoded = false;
            output = input;

            std::vector<std::uint8_t> decoded;
            std::string decode_error;
            if (try_decode_roblox_bytecode(input, decoded, decode_error)) {
                output = std::move(decoded);
                was_roblox_encoded = true;
                return true;
            }

            if (!decode_error.empty()) {
                error = decode_error;
                return false;
            }

            return true;
        }

        std::string format_double(double value)
        {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << value;
            std::string text = stream.str();
            std::replace(text.begin(), text.end(), 'e', 'E');
            return text;
        }

        std::string generate_guid_string()
        {
            std::random_device rd;
            std::mt19937_64 gen(((static_cast<std::uint64_t>(rd()) << 32U) ^ static_cast<std::uint64_t>(rd())));
            std::uniform_int_distribution<std::uint32_t> dist32(0, 0xffffffffu);
            std::uniform_int_distribution<std::uint16_t> dist16(0, 0xffffu);

            const std::uint32_t d1 = dist32(gen);
            const std::uint16_t d2 = dist16(gen);
            std::uint16_t d3 = dist16(gen);
            std::uint16_t d4 = dist16(gen);
            std::array<std::uint8_t, 6> d5{};
            for (auto& byte : d5)
                byte = static_cast<std::uint8_t>(dist16(gen) & 0xffu);

            d3 = static_cast<std::uint16_t>((d3 & 0x0fffu) | 0x4000u);
            d4 = static_cast<std::uint16_t>((d4 & 0x3fffu) | 0x8000u);

            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::hex << std::nouppercase << std::setfill('0')
                   << std::setw(8) << d1 << '-'
                   << std::setw(4) << d2 << '-'
                   << std::setw(4) << d3 << '-'
                   << std::setw(4) << d4 << '-';
            for (std::size_t i = 0; i < d5.size(); ++i)
                stream << std::setw(2) << static_cast<int>(d5[i]);
            return stream.str();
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

        std::string lower_constant_type_name(ConstantType type)
        {
            switch (type) {
            case ConstantType::Nil:
                return "nil";
            case ConstantType::Bool:
                return "bool";
            case ConstantType::Number:
                return "number";
            case ConstantType::String:
                return "string";
            case ConstantType::Import:
                return "import";
            case ConstantType::Table:
                return "table";
            case ConstantType::Closure:
                return "closure";
            case ConstantType::Vector:
                return "vector";
            case ConstantType::TableWithConstants:
                return "tablewithconstants";
            case ConstantType::Integer:
                return "integer";
            }

            return "unknown";
        }

        template <typename T>
        std::string left_align(T value, int width)
        {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::left << std::setw(width) << value;
            return stream.str();
        }

        template <typename T>
        std::string right_align(T value, int width)
        {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::right << std::setw(width) << value;
            return stream.str();
        }

        std::string pad3(std::size_t value)
        {
            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::setw(3) << std::setfill('0') << value;
            return stream.str();
        }
    }

    DecompilerException::DecompilerException(Stage stage, const std::string& message)
        : std::runtime_error(message)
        , stage_(stage)
    {
    }

    Stage DecompilerException::stage() const noexcept
    {
        return stage_;
    }

    void DecompilerException::assert_or_throw(bool condition, Stage stage, std::string_view message)
    {
        if (!condition)
            throw DecompilerException(stage, std::string(message));
    }

    std::string_view opcode_name(OpCode code)
    {
        switch (code) {
        case OpCode::NOP: return "NOP";
        case OpCode::BREAK: return "BREAK";
        case OpCode::LOADNIL: return "LOADNIL";
        case OpCode::LOADB: return "LOADB";
        case OpCode::LOADN: return "LOADN";
        case OpCode::LOADK: return "LOADK";
        case OpCode::MOVE: return "MOVE";
        case OpCode::GETGLOBAL: return "GETGLOBAL";
        case OpCode::SETGLOBAL: return "SETGLOBAL";
        case OpCode::GETUPVAL: return "GETUPVAL";
        case OpCode::SETUPVAL: return "SETUPVAL";
        case OpCode::CLOSEUPVALS: return "CLOSEUPVALS";
        case OpCode::GETIMPORT: return "GETIMPORT";
        case OpCode::GETTABLE: return "GETTABLE";
        case OpCode::SETTABLE: return "SETTABLE";
        case OpCode::GETTABLEKS: return "GETTABLEKS";
        case OpCode::SETTABLEKS: return "SETTABLEKS";
        case OpCode::GETTABLEN: return "GETTABLEN";
        case OpCode::SETTABLEN: return "SETTABLEN";
        case OpCode::NEWCLOSURE: return "NEWCLOSURE";
        case OpCode::NAMECALL: return "NAMECALL";
        case OpCode::CALL: return "CALL";
        case OpCode::RETURN: return "RETURN";
        case OpCode::JUMP: return "JUMP";
        case OpCode::JUMPBACK: return "JUMPBACK";
        case OpCode::JUMPIF: return "JUMPIF";
        case OpCode::JUMPIFNOT: return "JUMPIFNOT";
        case OpCode::JUMPIFEQ: return "JUMPIFEQ";
        case OpCode::JUMPIFLE: return "JUMPIFLE";
        case OpCode::JUMPIFLT: return "JUMPIFLT";
        case OpCode::JUMPIFNOTEQ: return "JUMPIFNOTEQ";
        case OpCode::JUMPIFNOTLE: return "JUMPIFNOTLE";
        case OpCode::JUMPIFNOTLT: return "JUMPIFNOTLT";
        case OpCode::ADD: return "ADD";
        case OpCode::SUB: return "SUB";
        case OpCode::MUL: return "MUL";
        case OpCode::DIV: return "DIV";
        case OpCode::MOD: return "MOD";
        case OpCode::POW: return "POW";
        case OpCode::ADDK: return "ADDK";
        case OpCode::SUBK: return "SUBK";
        case OpCode::MULK: return "MULK";
        case OpCode::DIVK: return "DIVK";
        case OpCode::MODK: return "MODK";
        case OpCode::POWK: return "POWK";
        case OpCode::AND: return "AND";
        case OpCode::OR: return "OR";
        case OpCode::ANDK: return "ANDK";
        case OpCode::ORK: return "ORK";
        case OpCode::CONCAT: return "CONCAT";
        case OpCode::NOT: return "NOT";
        case OpCode::MINUS: return "MINUS";
        case OpCode::LENGTH: return "LENGTH";
        case OpCode::NEWTABLE: return "NEWTABLE";
        case OpCode::DUPTABLE: return "DUPTABLE";
        case OpCode::SETLIST: return "SETLIST";
        case OpCode::FORNPREP: return "FORNPREP";
        case OpCode::FORNLOOP: return "FORNLOOP";
        case OpCode::FORGLOOP: return "FORGLOOP";
        case OpCode::FORGPREP_INEXT: return "FORGPREP_INEXT";
        case OpCode::FASTCALL3: return "FASTCALL3";
        case OpCode::FORGPREP_NEXT: return "FORGPREP_NEXT";
        case OpCode::NATIVECALL: return "NATIVECALL";
        case OpCode::GETVARARGS: return "GETVARARGS";
        case OpCode::DUPCLOSURE: return "DUPCLOSURE";
        case OpCode::PREPVARARGS: return "PREPVARARGS";
        case OpCode::LOADKX: return "LOADKX";
        case OpCode::JUMPX: return "JUMPX";
        case OpCode::FASTCALL: return "FASTCALL";
        case OpCode::COVERAGE: return "COVERAGE";
        case OpCode::CAPTURE: return "CAPTURE";
        case OpCode::SUBRK: return "SUBRK";
        case OpCode::DIVRK: return "DIVRK";
        case OpCode::FASTCALL1: return "FASTCALL1";
        case OpCode::FASTCALL2: return "FASTCALL2";
        case OpCode::FASTCALL2K: return "FASTCALL2K";
        case OpCode::FORGPREP: return "FORGPREP";
        case OpCode::JUMPXEQKNIL: return "JUMPXEQKNIL";
        case OpCode::JUMPXEQKB: return "JUMPXEQKB";
        case OpCode::JUMPXEQKN: return "JUMPXEQKN";
        case OpCode::JUMPXEQKS: return "JUMPXEQKS";
        case OpCode::IDIV: return "IDIV";
        case OpCode::IDIVK: return "IDIVK";
        case OpCode::GETUDATAKS: return "GETUDATAKS";
        case OpCode::SETUDATAKS: return "SETUDATAKS";
        case OpCode::NAMECALLUDATA: return "NAMECALLUDATA";
        case OpCode::COUNT: return "COUNT";
        }

        return "UNKNOWN";
    }

    const OpProperties& get_op_properties(OpCode code)
    {
        static const std::array<OpProperties, static_cast<std::size_t>(OpCode::COUNT)> map = {{
            { OpCode::NOP, OpMode::None, false },
            { OpCode::BREAK, OpMode::None, false },
            { OpCode::LOADNIL, OpMode::iABC, false },
            { OpCode::LOADB, OpMode::iABC, false },
            { OpCode::LOADN, OpMode::iAD, false },
            { OpCode::LOADK, OpMode::iAD, false },
            { OpCode::MOVE, OpMode::iABC, false },
            { OpCode::GETGLOBAL, OpMode::iABC, true },
            { OpCode::SETGLOBAL, OpMode::iABC, true },
            { OpCode::GETUPVAL, OpMode::iABC, false },
            { OpCode::SETUPVAL, OpMode::iABC, false },
            { OpCode::CLOSEUPVALS, OpMode::iABC, false },
            { OpCode::GETIMPORT, OpMode::iAD, true },
            { OpCode::GETTABLE, OpMode::iABC, false },
            { OpCode::SETTABLE, OpMode::iABC, false },
            { OpCode::GETTABLEKS, OpMode::iABC, true },
            { OpCode::SETTABLEKS, OpMode::iABC, true },
            { OpCode::GETTABLEN, OpMode::iABC, false },
            { OpCode::SETTABLEN, OpMode::iABC, false },
            { OpCode::NEWCLOSURE, OpMode::iAD, false },
            { OpCode::NAMECALL, OpMode::iABC, true },
            { OpCode::CALL, OpMode::iABC, false },
            { OpCode::RETURN, OpMode::iABC, false },
            { OpCode::JUMP, OpMode::iAD, false },
            { OpCode::JUMPBACK, OpMode::iAD, false },
            { OpCode::JUMPIF, OpMode::iAD, false },
            { OpCode::JUMPIFNOT, OpMode::iAD, false },
            { OpCode::JUMPIFEQ, OpMode::iAD, true },
            { OpCode::JUMPIFLE, OpMode::iAD, true },
            { OpCode::JUMPIFLT, OpMode::iAD, true },
            { OpCode::JUMPIFNOTEQ, OpMode::iAD, true },
            { OpCode::JUMPIFNOTLE, OpMode::iAD, true },
            { OpCode::JUMPIFNOTLT, OpMode::iAD, true },
            { OpCode::ADD, OpMode::iABC, false },
            { OpCode::SUB, OpMode::iABC, false },
            { OpCode::MUL, OpMode::iABC, false },
            { OpCode::DIV, OpMode::iABC, false },
            { OpCode::MOD, OpMode::iABC, false },
            { OpCode::POW, OpMode::iABC, false },
            { OpCode::ADDK, OpMode::iABC, false },
            { OpCode::SUBK, OpMode::iABC, false },
            { OpCode::MULK, OpMode::iABC, false },
            { OpCode::DIVK, OpMode::iABC, false },
            { OpCode::MODK, OpMode::iABC, false },
            { OpCode::POWK, OpMode::iABC, false },
            { OpCode::AND, OpMode::iABC, false },
            { OpCode::OR, OpMode::iABC, false },
            { OpCode::ANDK, OpMode::iABC, false },
            { OpCode::ORK, OpMode::iABC, false },
            { OpCode::CONCAT, OpMode::iABC, false },
            { OpCode::NOT, OpMode::iABC, false },
            { OpCode::MINUS, OpMode::iABC, false },
            { OpCode::LENGTH, OpMode::iABC, false },
            { OpCode::NEWTABLE, OpMode::iABC, true },
            { OpCode::DUPTABLE, OpMode::iAD, false },
            { OpCode::SETLIST, OpMode::iABC, true },
            { OpCode::FORNPREP, OpMode::iAD, false },
            { OpCode::FORNLOOP, OpMode::iAD, false },
            { OpCode::FORGLOOP, OpMode::iAD, true },
            { OpCode::FORGPREP_INEXT, OpMode::iAD, false },
            { OpCode::FASTCALL3, OpMode::iABC, true },
            { OpCode::FORGPREP_NEXT, OpMode::iAD, false },
            { OpCode::NATIVECALL, OpMode::None, false },
            { OpCode::GETVARARGS, OpMode::iABC, false },
            { OpCode::DUPCLOSURE, OpMode::iAD, false },
            { OpCode::PREPVARARGS, OpMode::iABC, false },
            { OpCode::LOADKX, OpMode::iABC, true },
            { OpCode::JUMPX, OpMode::iE, false },
            { OpCode::FASTCALL, OpMode::iABC, false },
            { OpCode::COVERAGE, OpMode::iE, false },
            { OpCode::CAPTURE, OpMode::iABC, false },
            { OpCode::SUBRK, OpMode::iABC, false },
            { OpCode::DIVRK, OpMode::iABC, false },
            { OpCode::FASTCALL1, OpMode::iABC, false },
            { OpCode::FASTCALL2, OpMode::iABC, true },
            { OpCode::FASTCALL2K, OpMode::iABC, true },
            { OpCode::FORGPREP, OpMode::iAD, false },
            { OpCode::JUMPXEQKNIL, OpMode::iAD, true },
            { OpCode::JUMPXEQKB, OpMode::iAD, true },
            { OpCode::JUMPXEQKN, OpMode::iAD, true },
            { OpCode::JUMPXEQKS, OpMode::iAD, true },
            { OpCode::IDIV, OpMode::iABC, false },
            { OpCode::IDIVK, OpMode::iABC, false },
            { OpCode::GETUDATAKS, OpMode::iABC, true },
            { OpCode::SETUDATAKS, OpMode::iABC, true },
            { OpCode::NAMECALLUDATA, OpMode::iABC, true },
        }};

        const auto index = static_cast<std::size_t>(code);
        if (index >= map.size())
            throw DecompilerException(Stage::Deserializer, "unhandled operation code");

        return map[index];
    }

    std::string_view constant_type_name(std::uint8_t type_value)
    {
        switch (static_cast<ConstantType>(type_value)) {
        case ConstantType::Nil: return "Nil";
        case ConstantType::Bool: return "Bool";
        case ConstantType::Number: return "Number";
        case ConstantType::String: return "String";
        case ConstantType::Import: return "Import";
        case ConstantType::Table: return "Table";
        case ConstantType::Closure: return "Closure";
        case ConstantType::Vector: return "Vector";
        case ConstantType::TableWithConstants: return "TableWithConstants";
        case ConstantType::Integer: return "Integer";
        }
        return "Unknown";
    }

    Instruction::Instruction(std::uint32_t value, OpCodeEncoding encoding)
        : value_(value)
        , encoding_(encoding)
    {
    }

    std::uint32_t Instruction::value() const noexcept { return value_; }
    std::uint8_t Instruction::a() const noexcept { return static_cast<std::uint8_t>((value_ >> 8U) & 0xffU); }
    std::uint8_t Instruction::b() const noexcept { return static_cast<std::uint8_t>((value_ >> 16U) & 0xffU); }
    std::uint8_t Instruction::c() const noexcept { return static_cast<std::uint8_t>((value_ >> 24U) & 0xffU); }
    std::int32_t Instruction::d() const noexcept { return static_cast<std::int32_t>(value_) >> 16; }
    std::int32_t Instruction::e() const noexcept { return static_cast<std::int32_t>(value_) >> 8; }

    OpCode Instruction::code() const
    {
        std::uint32_t raw_code = value_ & 0xffU;
        if (encoding_ == OpCodeEncoding::Client)
            raw_code *= 203U;

        return static_cast<OpCode>(raw_code);
    }

    const OpProperties& Instruction::properties() const
    {
        return get_op_properties(code());
    }

    BytecodeReader::BytecodeReader(std::vector<std::uint8_t> bytes)
        : bytes_(std::move(bytes))
    {
    }

    std::size_t BytecodeReader::length() const noexcept { return bytes_.size(); }
    std::size_t BytecodeReader::position() const noexcept { return position_; }

    void BytecodeReader::set_position(std::size_t value)
    {
        if (value > bytes_.size())
            throw std::out_of_range("bytecode reader position out of range");
        position_ = value;
    }

    template <typename T>
    T BytecodeReader::read_pod()
    {
        if (position_ + sizeof(T) > bytes_.size())
            throw std::out_of_range("unexpected end of bytecode stream");

        T value{};
        std::memcpy(&value, bytes_.data() + position_, sizeof(T));
        position_ += sizeof(T);
        return value;
    }

    bool BytecodeReader::read_boolean()
    {
        const auto value = read_byte();
        if (value == 0 || value == 1)
            return value != 0;

        throw std::runtime_error("ReadBoolean encountered non-boolean value");
    }

    std::int16_t BytecodeReader::read_int16() { return read_pod<std::int16_t>(); }
    std::uint16_t BytecodeReader::read_uint16() { return read_pod<std::uint16_t>(); }
    std::int32_t BytecodeReader::read_int32() { return read_pod<std::int32_t>(); }
    std::uint32_t BytecodeReader::read_uint32() { return read_pod<std::uint32_t>(); }
    std::uint64_t BytecodeReader::read_uint64() { return read_pod<std::uint64_t>(); }
    float BytecodeReader::read_single() { return read_pod<float>(); }
    double BytecodeReader::read_double() { return read_pod<double>(); }

    std::uint32_t BytecodeReader::read_uint32_compressed()
    {
        std::uint32_t result = 0;
        int shift = 0;
        std::uint8_t b = 0;
        do {
            b = read_byte();
            result |= static_cast<std::uint32_t>(b & 127U) << shift;
            shift += 7;
        } while ((b & 128U) != 0U);
        return result;
    }

    std::uint64_t BytecodeReader::read_uint64_compressed()
    {
        std::uint64_t result = 0;
        int shift = 0;
        std::uint8_t b = 0;
        do {
            b = read_byte();
            result |= static_cast<std::uint64_t>(b & 127U) << shift;
            shift += 7;
        } while ((b & 128U) != 0U);
        return result;
    }

    std::int32_t BytecodeReader::read_int32_compressed()
    {
        return static_cast<std::int32_t>(read_uint32_compressed());
    }

    std::uint8_t BytecodeReader::read_byte()
    {
        if (position_ >= bytes_.size())
            throw std::out_of_range("unexpected end of bytecode stream");
        return bytes_[position_++];
    }

    std::vector<std::uint8_t> BytecodeReader::read_bytes(std::size_t count)
    {
        if (position_ + count > bytes_.size())
            throw std::out_of_range("unexpected end of bytecode stream");

        std::vector<std::uint8_t> result(bytes_.begin() + static_cast<std::ptrdiff_t>(position_),
                                         bytes_.begin() + static_cast<std::ptrdiff_t>(position_ + count));
        position_ += count;
        return result;
    }

    std::string BytecodeReader::read_ascii(std::size_t count)
    {
        const auto bytes = read_bytes(count);
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    int BytecodeReader::peek() const
    {
        if (position_ >= bytes_.size())
            return -1;
        return bytes_[position_];
    }

    std::string DebugInfo::to_string() const
    {
        return "DebugInfo enabled.";
    }

    Constant::Constant(ConstantType type)
        : type_(type)
    {
    }

    ConstantType Constant::type() const noexcept { return type_; }

    NilConstant::NilConstant()
        : Constant(ConstantType::Nil)
    {
    }

    std::string NilConstant::to_string() const { return "nil"; }

    BoolConstant::BoolConstant(bool value)
        : Constant(ConstantType::Bool)
        , value_(value)
    {
    }

    bool BoolConstant::value() const noexcept { return value_; }
    std::string BoolConstant::to_string() const { return value_ ? "true" : "false"; }

    NumberConstant::NumberConstant(double value)
        : Constant(ConstantType::Number)
        , value_(value)
    {
    }

    double NumberConstant::value() const noexcept { return value_; }
    std::string NumberConstant::to_string() const { return format_double(value_); }

    IntegerConstant::IntegerConstant(std::int64_t value)
        : Constant(ConstantType::Integer)
        , value_(value)
    {
    }

    std::int64_t IntegerConstant::value() const noexcept { return value_; }
    std::string IntegerConstant::to_string() const { return std::to_string(value_); }

    VectorConstant::VectorConstant(std::vector<float> value)
        : Constant(ConstantType::Vector)
        , value_(std::move(value))
    {
    }

    const std::vector<float>& VectorConstant::value() const noexcept { return value_; }
    std::string VectorConstant::to_string() const { return vector_to_string(value_); }

    StringConstant::StringConstant(std::string value)
        : Constant(ConstantType::String)
        , value_(std::move(value))
    {
    }

    const std::string& StringConstant::value() const noexcept { return value_; }
    std::string StringConstant::to_string() const { return "\"" + value_ + "\""; }

    ImportConstant::ImportConstant(std::vector<std::shared_ptr<StringConstant>> names)
        : Constant(ConstantType::Import)
        , value_(std::move(names))
    {
    }

    const std::vector<std::shared_ptr<StringConstant>>& ImportConstant::value() const noexcept { return value_; }
    std::string ImportConstant::to_string() const
    {
        std::ostringstream stream;
        stream << "[";
        for (std::size_t i = 0; i < value_.size(); ++i) {
            if (i != 0)
                stream << ",";
            stream << value_[i]->to_string();
        }
        stream << "]";
        return stream.str();
    }

    std::string TableConstantEntry::to_string() const
    {
        if (!value)
            return key ? key->to_string() : "nil";
        return "[" + (key ? key->to_string() : std::string("nil")) + "]=" + value->to_string();
    }

    TableConstant::TableConstant(std::vector<TableConstantEntry> entries, bool has_packed_values)
        : Constant(has_packed_values ? ConstantType::TableWithConstants : ConstantType::Table)
        , value_(std::move(entries))
    {
    }

    const std::vector<TableConstantEntry>& TableConstant::value() const noexcept { return value_; }
    std::string TableConstant::to_string() const
    {
        std::ostringstream stream;
        stream << "{";
        for (std::size_t i = 0; i < value_.size(); ++i) {
            if (i != 0)
                stream << ", ";
            stream << value_[i].to_string();
        }
        stream << "}";
        return stream.str();
    }

    ClosureConstant::ClosureConstant(std::int32_t index)
        : Constant(ConstantType::Closure)
        , value_(index)
    {
    }

    std::int32_t ClosureConstant::value() const noexcept { return value_; }
    std::string ClosureConstant::to_string() const { return std::to_string(value_); }

    std::shared_ptr<Function> Function::get_function(std::size_t index) const
    {
        if (!global_functions)
            throw DecompilerException(Stage::Deserializer, "global function table was not set");
        return global_functions->at(static_cast<std::size_t>(functions.at(index)));
    }

    std::shared_ptr<Constant> Function::get_constant(std::size_t pc) const
    {
        return constants.at(static_cast<std::size_t>(instructions.at(pc).value()));
    }

    std::string Function::to_string() const
    {
        std::ostringstream builder;
        builder.imbue(std::locale::classic());

        builder << static_cast<int>(parameters) << (is_vararg ? "+" : "") << " param(s), "
                << static_cast<int>(max_stack_size) << " slot(s), " << static_cast<int>(max_upvalues)
                << " upvalue(s), " << constants.size() << " constant(s), " << functions.size() << " function(s)\n";

        builder << "function " << (debug_name.empty() ? "main" : debug_name) << "(";
        for (std::size_t i = 0; i < parameters; ++i) {
            if (i != 0)
                builder << ", ";
            builder << "v" << (i + 1);
        }
        if (is_vararg) {
            if (parameters != 0)
                builder << ", ";
            builder << "...";
        }
        builder << ")";
        if (line_info && !line_info->line_info_list.empty()) {
            builder << " -- line " << static_cast<int>(line_info->line_info_list.front()) << " through "
                    << static_cast<int>(line_info->line_info_list.back());
        }
        builder << "\n";

        for (std::size_t i = 0; i < instructions.size(); ++i) {
            const Instruction& instruction = instructions[i];
            const OpProperties& properties = instruction.properties();

            builder << pad3(i);

            switch (properties.mode) {
            case OpMode::iABC:
                builder << "   " << left_align(opcode_name(properties.code), 10) << "\t " << right_align(static_cast<int>(instruction.a()), 5)
                        << " " << static_cast<int>(instruction.b()) << " " << static_cast<int>(instruction.c()) << "\n";
                break;
            case OpMode::iAD:
                builder << "   " << left_align(opcode_name(properties.code), 10) << "\t " << right_align(static_cast<int>(instruction.a()), 5)
                        << " " << instruction.d() << "\n";
                break;
            case OpMode::iE:
                builder << "   " << left_align(opcode_name(properties.code), 10) << "\t " << right_align(instruction.e(), 5) << "\n";
                break;
            case OpMode::AUX:
            case OpMode::None:
                builder << "\n";
                break;
            }

            if (properties.has_aux) {
                builder << pad3(i + 1);
                builder << "   " << left_align("   AUX", 10) << "\t " << right_align(static_cast<int>(instructions[++i].value()), 5)
                        << "\n";
            }
        }

        if (debug_info)
            builder << "\n" << debug_info->to_string();

        builder << "\n   constants (" << constants.size() << ")\n";
        for (std::size_t i = 0; i < constants.size(); ++i) {
            builder << "      " << left_align(i + 1, 10) << " " << left_align(lower_constant_type_name(constants[i]->type()), 10)
                    << " " << left_align(constants[i]->to_string(), 10) << "\n";
        }

        builder << "end -- function id: " << id << "\n";
        return builder.str();
    }

    std::string Chunk::to_string() const
    {
        std::ostringstream builder;
        builder.imbue(std::locale::classic());
        for (const auto& function : functions)
            builder << function->to_string() << "\n";
        builder << "Main Function: " << main_index;
        return builder.str();
    }

    Deserializer::Deserializer(std::vector<std::uint8_t> bytes, OpCodeEncoding encoding)
        : reader_(std::move(bytes))
        , encoding_(encoding)
    {
    }

    Chunk Deserializer::deserialize()
    {
        Chunk chunk;
        version_ = reader_.read_byte();

        if (version_ == 0)
            throw DecompilerException(Stage::Deserializer, reader_.read_ascii(reader_.length() - 1));

        if (version_ < k_min_version || version_ > k_max_version)
            throw DecompilerException(Stage::Deserializer, "Bytecode version mismatch");

        if (version_ >= 4) {
            types_version_ = reader_.read_byte();
            if (types_version_ < k_min_type_version || types_version_ > k_max_type_version)
                throw DecompilerException(Stage::Deserializer, "Type version mismatch");
        }

        auto strings = read_strings();
        if (version_ >= 4 && types_version_ >= 3)
            read_userdata_type_map();

        chunk.functions = read_function_prototypes(strings);
        for (const auto& function : chunk.functions)
            function->global_functions = &chunk.functions;
        chunk.main_index = reader_.read_int32_compressed();
        return chunk;
    }

    std::vector<std::string> Deserializer::read_strings()
    {
        const int size = reader_.read_int32_compressed();
        std::vector<std::string> strings;
        strings.reserve(static_cast<std::size_t>(size));
        while (static_cast<int>(strings.size()) < size) {
            const int string_size = reader_.read_int32_compressed();
            strings.push_back(reader_.read_ascii(static_cast<std::size_t>(string_size)));
        }
        return strings;
    }

    std::string Deserializer::read_string(const std::vector<std::string>& strings)
    {
        const int id = reader_.read_int32_compressed();
        return id == 0 || id > static_cast<int>(strings.size()) ? std::string{} : strings[static_cast<std::size_t>(id - 1)];
    }

    void Deserializer::read_userdata_type_map()
    {
        while (reader_.read_byte() != 0)
            static_cast<void>(reader_.read_int32_compressed());
    }

    std::vector<std::shared_ptr<Function>> Deserializer::read_function_prototypes(const std::vector<std::string>& strings)
    {
        const int size = reader_.read_int32_compressed();
        std::vector<std::shared_ptr<Function>> functions;
        functions.reserve(static_cast<std::size_t>(size));
        while (static_cast<int>(functions.size()) < size)
            functions.push_back(read_function(functions, strings));
        return functions;
    }

    std::shared_ptr<Function> Deserializer::read_function(std::vector<std::shared_ptr<Function>>& functions,
                                                          const std::vector<std::string>& strings)
    {
        auto function = std::make_shared<Function>();
        function->id = static_cast<std::int32_t>(functions.size());
        function->max_stack_size = reader_.read_byte();
        function->parameters = reader_.read_byte();
        function->max_upvalues = reader_.read_byte();
        function->is_vararg = reader_.read_byte() == 1;

        if (version_ >= 4) {
            function->flags = reader_.read_byte();
            const int types_size = reader_.read_int32_compressed();
            if (types_size > 0)
                function->types = reader_.read_bytes(static_cast<std::size_t>(types_size));
        }

        function->instructions = read_instructions();
        function->constants = read_constants(strings);
        function->functions = read_function_refs();
        function->line_defined = reader_.read_int32_compressed();
        function->debug_name = read_string(strings);
        function->line_info = read_line_info(function->instructions.size());
        function->debug_info = read_debug_info(strings);
        return function;
    }

    std::vector<Instruction> Deserializer::read_instructions()
    {
        const int size = reader_.read_int32_compressed();
        std::vector<Instruction> instructions;
        instructions.reserve(static_cast<std::size_t>(size));
        while (static_cast<int>(instructions.size()) < size) {
            Instruction instruction(reader_.read_uint32(), encoding_);
            const OpProperties& properties = instruction.properties();
            instructions.push_back(instruction);
            if (properties.has_aux)
                instructions.emplace_back(reader_.read_uint32(), OpCodeEncoding::None);
        }
        return instructions;
    }

    std::vector<std::shared_ptr<Constant>> Deserializer::read_constants(const std::vector<std::string>& strings)
    {
        const int size = reader_.read_int32_compressed();
        std::vector<std::shared_ptr<Constant>> constants;
        constants.reserve(static_cast<std::size_t>(size));
        while (static_cast<int>(constants.size()) < size)
            constants.push_back(read_constant(strings, constants));
        return constants;
    }

    std::shared_ptr<Constant> Deserializer::read_constant(const std::vector<std::string>& strings,
                                                          const std::vector<std::shared_ptr<Constant>>& constants)
    {
        const std::uint8_t type_value = reader_.read_byte();
        const auto constant_type = static_cast<ConstantType>(type_value);

        switch (constant_type) {
        case ConstantType::Nil:
            return std::make_shared<NilConstant>();
        case ConstantType::Bool:
            return std::make_shared<BoolConstant>(reader_.read_boolean());
        case ConstantType::Number:
            return std::make_shared<NumberConstant>(reader_.read_double());
        case ConstantType::Integer: {
            const bool negative = reader_.read_byte() != 0;
            const std::uint64_t raw_value = reader_.read_uint64_compressed();
            const std::int64_t value = negative ? -static_cast<std::int64_t>(raw_value) : static_cast<std::int64_t>(raw_value);
            return std::make_shared<IntegerConstant>(value);
        }
        case ConstantType::Vector: {
            std::vector<float> values;
            values.push_back(reader_.read_single());
            values.push_back(reader_.read_single());
            values.push_back(reader_.read_single());
            values.push_back(reader_.read_single());
            return std::make_shared<VectorConstant>(std::move(values));
        }
        case ConstantType::String:
            return std::make_shared<StringConstant>(read_string(strings));
        case ConstantType::Import: {
            const std::uint32_t id = reader_.read_uint32();
            const int count = static_cast<int>(id >> 30U);
            std::vector<std::shared_ptr<StringConstant>> names;
            names.reserve(static_cast<std::size_t>(count));
            if (count > 0)
                names.push_back(std::dynamic_pointer_cast<StringConstant>(constants.at((id >> 20U) & 1023U)));
            if (count > 1)
                names.push_back(std::dynamic_pointer_cast<StringConstant>(constants.at((id >> 10U) & 1023U)));
            if (count > 2)
                names.push_back(std::dynamic_pointer_cast<StringConstant>(constants.at(id & 1023U)));
            return std::make_shared<ImportConstant>(std::move(names));
        }
        case ConstantType::Table:
        case ConstantType::TableWithConstants: {
            const int size = reader_.read_int32_compressed();
            std::vector<TableConstantEntry> entries;
            entries.reserve(static_cast<std::size_t>(size));
            while (static_cast<int>(entries.size()) < size) {
                TableConstantEntry entry{};
                entry.key = constants.at(static_cast<std::size_t>(reader_.read_int32_compressed()));
                if (constant_type == ConstantType::TableWithConstants) {
                    const int constant_index = reader_.read_int32();
                    if (constant_index >= 0 && constant_index < static_cast<int>(constants.size()))
                        entry.value = constants[static_cast<std::size_t>(constant_index)];
                }
                entries.push_back(std::move(entry));
            }
            return std::make_shared<TableConstant>(std::move(entries), constant_type == ConstantType::TableWithConstants);
        }
        case ConstantType::Closure:
            return std::make_shared<ClosureConstant>(reader_.read_int32_compressed());
        }

        throw DecompilerException(Stage::Deserializer, "Constant is not defined");
    }

    std::vector<std::int32_t> Deserializer::read_function_refs()
    {
        const int size = reader_.read_int32_compressed();
        std::vector<std::int32_t> refs;
        refs.reserve(static_cast<std::size_t>(size));
        while (static_cast<int>(refs.size()) < size)
            refs.push_back(reader_.read_int32_compressed());
        return refs;
    }

    std::optional<LineInfo> Deserializer::read_line_info(std::size_t instruction_count)
    {
        if (!reader_.read_boolean())
            return std::nullopt;

        LineInfo info;
        info.line_gap_log = reader_.read_byte();
        const int intervals = ((static_cast<int>(instruction_count) - 1) >> info.line_gap_log) + 1;

        info.line_info_list.reserve(instruction_count);
        std::uint8_t last_offset = 1;
        while (info.line_info_list.size() < instruction_count) {
            last_offset = static_cast<std::uint8_t>(last_offset + reader_.read_byte());
            info.line_info_list.push_back(last_offset);
        }

        info.abs_line_info_list.reserve(static_cast<std::size_t>(intervals));
        std::int32_t last_line = 0;
        while (static_cast<int>(info.abs_line_info_list.size()) < intervals) {
            last_line += reader_.read_int32();
            info.abs_line_info_list.push_back(last_line);
        }

        return info;
    }

    std::optional<DebugInfo> Deserializer::read_debug_info(const std::vector<std::string>& strings)
    {
        if (!reader_.read_boolean())
            return std::nullopt;

        DebugInfo info;
        const int size_vars = reader_.read_int32_compressed();
        info.locals.reserve(static_cast<std::size_t>(size_vars));
        while (static_cast<int>(info.locals.size()) < size_vars) {
            LocalVariable variable;
            variable.name = read_string(strings);
            variable.start_pc = reader_.read_int32_compressed();
            variable.end_pc = reader_.read_int32_compressed();
            variable.slot = reader_.read_byte();
            info.locals.push_back(std::move(variable));
        }

        const int size_upvals = reader_.read_int32_compressed();
        info.upvalues.reserve(static_cast<std::size_t>(size_upvals));
        while (static_cast<int>(info.upvalues.size()) < size_upvals)
            info.upvalues.push_back(read_string(strings));

        return info;
    }

    Decompiler::Decompiler(std::vector<std::uint8_t> bytes, DecompilerOptions options)
        : options_(std::move(options))
        , chunk_(Deserializer(std::move(bytes), options_.encoding).deserialize())
        , guid_(generate_guid_string())
    {
    }

    void Decompiler::decompile(std::ostream& output) const
    {
        Lifter lifter(chunk_, options_);
        auto program = lifter.lift_program();

        Output decompile_output(output);
        if (options_.header_enabled) {
            decompile_output.write_line("-- Decompiled by charm");
            decompile_output.write_line();
            decompile_output.write_line("-- Bytecode (Base64):");
            decompile_output.write_line();
        }

        program->write(decompile_output);
        decompile_output.flush();
    }

    const std::string& Decompiler::guid() const noexcept
    {
        return guid_;
    }

    std::string Decompiler::disassemble() const
    {
        return chunk_.to_string();
    }

    bool read_file_bytes(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes, std::string& error)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream) {
            error = "failed to open input file";
            return false;
        }

        stream.seekg(0, std::ios::end);
        const auto size = stream.tellg();
        stream.seekg(0, std::ios::beg);
        if (size < 0) {
            error = "failed to read input file size";
            return false;
        }

        bytes.resize(static_cast<std::size_t>(size));
        if (!bytes.empty())
            stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

        if (!stream && !bytes.empty()) {
            error = "failed to read input file";
            return false;
        }

        return true;
    }

    bool prepare_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                std::vector<std::uint8_t>& output,
                                std::string& error)
    {
        bool was_roblox_encoded = false;
        return prepare_bytecode_bytes_internal(input, output, error, was_roblox_encoded);
    }

    bool decompile_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                  const DecompilerOptions& options,
                                  std::string& output,
                                  std::string& error)
    {
        output.clear();
        error.clear();

        std::vector<std::uint8_t> prepared;
        bool was_roblox_encoded = false;
        if (!prepare_bytecode_bytes_internal(input, prepared, error, was_roblox_encoded))
            return false;

        try {
            DecompilerOptions effective_options = options;
            if (was_roblox_encoded && effective_options.encoding == OpCodeEncoding::None)
                effective_options.encoding = OpCodeEncoding::Client;

            const Decompiler decompiler(std::move(prepared), std::move(effective_options));
            std::ostringstream stream;
            decompiler.decompile(stream);
            output = stream.str();
            return true;
        } catch (const std::exception& ex) {
            error = ex.what();
            return false;
        }
    }

    bool disassemble_bytecode_bytes(const std::vector<std::uint8_t>& input,
                                    OpCodeEncoding encoding,
                                    std::string& output,
                                    std::string& error)
    {
        output.clear();
        error.clear();

        std::vector<std::uint8_t> prepared;
        bool was_roblox_encoded = false;
        if (!prepare_bytecode_bytes_internal(input, prepared, error, was_roblox_encoded))
            return false;

        try {
            if (was_roblox_encoded && encoding == OpCodeEncoding::None)
                encoding = OpCodeEncoding::Client;

            const Decompiler decompiler(std::move(prepared), { .encoding = encoding });
            output = decompiler.disassemble();
            return true;
        } catch (const std::exception& ex) {
            error = ex.what();
            return false;
        }
    }

    bool try_decode_roblox_bytecode(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output, std::string& error)
    {
        output.clear();
        error.clear();

        static constexpr std::array<std::uint8_t, 4> signature{ 'R', 'S', 'B', '1' };
        static constexpr std::uint8_t bytecode_hash_multiplier = 41;
        static constexpr std::uint32_t bytecode_hash_seed = 42u;
        static constexpr std::uint32_t max_decompressed_size = 128u * 1024u * 1024u;

        if (input.size() < 8)
            return false;

        std::array<std::uint8_t, 4> hash_bytes{};
        for (std::size_t index = 0; index < hash_bytes.size(); ++index) {
            const std::uint8_t value = static_cast<std::uint8_t>(input[index] ^ signature[index]);
            hash_bytes[index] = static_cast<std::uint8_t>((value - static_cast<std::uint8_t>(index * bytecode_hash_multiplier)) & 0xffu);
        }

        std::vector<std::uint8_t> compressed_data = input;
        for (std::size_t index = 0; index < compressed_data.size(); ++index) {
            const int xor_value = (hash_bytes[index & 3u] + static_cast<int>(index * bytecode_hash_multiplier)) & 0xff;
            compressed_data[index] = static_cast<std::uint8_t>(compressed_data[index] ^ static_cast<std::uint8_t>(xor_value));
        }

        const std::uint32_t expected_hash =
            static_cast<std::uint32_t>(hash_bytes[0]) |
            (static_cast<std::uint32_t>(hash_bytes[1]) << 8u) |
            (static_cast<std::uint32_t>(hash_bytes[2]) << 16u) |
            (static_cast<std::uint32_t>(hash_bytes[3]) << 24u);

        const std::uint32_t actual_hash = xxh32_hash(compressed_data.data(), compressed_data.size(), bytecode_hash_seed);
        if (actual_hash != expected_hash)
            return false;

        const std::uint32_t decompressed_size =
            static_cast<std::uint32_t>(compressed_data[4]) |
            (static_cast<std::uint32_t>(compressed_data[5]) << 8u) |
            (static_cast<std::uint32_t>(compressed_data[6]) << 16u) |
            (static_cast<std::uint32_t>(compressed_data[7]) << 24u);
        if (decompressed_size == 0 || decompressed_size > max_decompressed_size)
            return false;

        output.resize(decompressed_size);
        const size_t decompressed_result = ZSTD_decompress(
            output.data(),
            output.size(),
            compressed_data.data() + 8,
            compressed_data.size() - 8);
        if (ZSTD_isError(decompressed_result) != 0u) {
            output.clear();
            return false;
        }

        if (decompressed_result != decompressed_size) {
            output.clear();
            return false;
        }

        return true;
    }
}
