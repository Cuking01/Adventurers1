#include "advcc/image.hpp"

#include "opcodes.hpp"

#include <algorithm>
#include <array>
#include <iomanip>
#include <istream>
#include <locale>
#include <ostream>
#include <sstream>
#include <stdexcept>

namespace advcc {
namespace {
namespace vm = adventure::vm;
using ir::Index;
using ir::Op;
using ir::Type;
using ir::Word;
using vm::Mode;

constexpr Index magic = 0x4d564441; // ADVM
constexpr Index version = 1;
constexpr Word maxBytes = 64 * 1024 * 1024;
constexpr Index maxName = 65535;
constexpr Index maxSystems = 65535;
constexpr Word maxArguments = 1 << 20; // aggregate across all signatures

// Wire tags are positions in the v1 tables, never host enum values.
constexpr std::array types{Type::unit, Type::i64, Type::u64, Type::f64, Type::pointer, Type::mask};
constexpr std::array modes{Mode::unused,           Mode::local,    Mode::indirect, Mode::absolute,
                           Mode::indirectAbsolute, Mode::immediate};
constexpr std::array opcodes{
    Op::MOV,   Op::LEA,  Op::ADD,   Op::SUB,   Op::MUL,   Op::NEG,  Op::UDIV, Op::SDIV, Op::UREM,
    Op::SREM,  Op::AND,  Op::OR,    Op::XOR,   Op::NOT,   Op::SHL,  Op::SHR,  Op::SAR,  Op::FADD,
    Op::FSUB,  Op::FMUL, Op::FDIV,  Op::FNEG,  Op::I2F,   Op::U2F,  Op::F2I,  Op::F2U,  Op::EQ,
    Op::NE,    Op::SLT,  Op::ULT,   Op::SLE,   Op::ULE,   Op::FEQ,  Op::FLT,  Op::FLE,  Op::JMP,
    Op::JZ,    Op::JNZ,  Op::CALL,  Op::RET,   Op::SYS,   Op::NOP,  Op::TRAP, Op::CMOV, Op::SEL,
    Op::IADD3, Op::IMAD, Op::LOP3,  Op::FMAD,  Op::SMIN,  Op::SMAX, Op::UMIN, Op::UMAX, Op::FMIN,
    Op::FMAX,  Op::FABS, Op::FTEST, Op::FSQRT, Op::GETPC, Op::JMPR, Op::CALLR};

void require(bool condition, const char* why) {
    if (!condition) throw std::invalid_argument(std::string("ADVM image: ") + why);
}

unsigned tag(const auto& table, auto item) {
    auto it = std::find(table.begin(), table.end(), item);
    require(it != table.end(), "unknown wire value");
    return unsigned(it - table.begin());
}

auto decoded(const auto& table, unsigned id) {
    require(id < table.size(), "unknown wire tag");
    return table[id];
}

void checkName(std::string_view name) {
    require(name.size() <= maxName, "name too long");
    for (unsigned char c : name)
        require(c >= 32 && c != 127, "control character in name");
}

void checkShape(const Image& image, const vm::Options& limits) {
    const auto& p = image.program;
    require(image.names.size() == p.functions.size(), "function labels missing");
    require(p.entry < p.functions.size(), "invalid entry");
    require(image.initializer == ir::none || image.initializer < p.functions.size(), "invalid initializer");
    if (image.initializer == p.entry)
        require(image.result == Type::unit && image.arguments.empty(),
                "initializer must take and return void");
    require(image.systems.size() <= maxSystems, "too many system calls");
    Word remaining = maxArguments;
    auto signature = [&](Type result, const std::vector<Type>& args, Index slots) {
        tag(types, result);
        require(args.size() <= remaining, "too many arguments");
        remaining -= args.size();
        require(args.size() + (result != Type::unit) <= slots, "signature exceeds frame");
        for (Type t : args)
            require(tag(types, t) != 0, "void argument");
    };
    signature(image.result, image.arguments, p.functions[p.entry].slots);
    // VM validation checks SYS frame windows. Image metadata never grants
    // permission to perform a call or chooses its cost on the receiving host.
    std::vector<vm::SystemCall> stubs;
    for (const auto& sys : image.systems) {
        checkName(sys.name);
        signature(sys.result, sys.arguments, limits.words);
        stubs.push_back({Index(sys.arguments.size()), Index(sys.result != Type::unit), 1,
                         [](auto, auto) { return false; }});
    }
    for (const auto& name : image.names)
        checkName(name);
    vm::validate(p, limits, stubs);
}

constexpr vm::Options formatLimits{.words = ir::none, .maxInstructions = ir::none};

// Fixed-width little-endian integers. The byte budget bounds metadata too,
// even when a caller opts into very large VM limits.
struct Writer {
    std::ostream& out;
    Word left = maxBytes;
    void bytes(const char* data, std::size_t length) {
        require(length <= left, "too large");
        left -= length;
        if (!out.write(data, std::streamsize(length))) throw std::runtime_error("cannot write ADVM image");
    }
    void integer(Word value, unsigned n) {
        char buffer[8];
        for (unsigned i = 0; i < n; ++i)
            buffer[i] = char((value >> (8 * i)) & 255);
        bytes(buffer, n);
    }
    void u32(Word value) {
        require(value <= ir::none, "field overflow");
        integer(value, 4);
    }
    void text(std::string_view name) {
        u32(name.size());
        bytes(name.data(), name.size());
    }
    void signature(Type result, const std::vector<Type>& args) {
        integer(tag(types, result), 1);
        u32(args.size());
        for (Type t : args)
            integer(tag(types, t), 1);
    }
};

struct Reader {
    std::istream& in;
    Word left = maxBytes;
    Word remaining = maxArguments;
    void bytes(char* data, std::size_t length) {
        require(length <= left, "too large");
        left -= length;
        require(bool(in.read(data, std::streamsize(length))), "incomplete image");
    }
    Word integer(unsigned n) {
        char buffer[8];
        bytes(buffer, n);
        Word value = 0;
        for (unsigned i = 0; i < n; ++i)
            value |= Word(static_cast<unsigned char>(buffer[i])) << (8 * i);
        return value;
    }
    Index u8() { return Index(integer(1)); }
    Index u32() { return Index(integer(4)); }
    std::string text() {
        const auto n = u32();
        require(n <= maxName && n <= left, "name too long");
        std::string name(n, '\0');
        bytes(name.data(), n);
        checkName(name);
        return name;
    }
    void signature(Type& result, std::vector<Type>& args, Index words) {
        result = decoded(types, u8());
        const Word count = u32();
        require(count + (result != Type::unit) <= words && count <= left && count <= remaining,
                "too many arguments");
        remaining -= count;
        for (Word i = 0; i < count; ++i) {
            const auto type = decoded(types, u8());
            require(type != Type::unit, "void argument");
            args.push_back(type);
        }
    }
};

void operand(std::ostream& out, const vm::Instruction& ins, unsigned i) {
    const Word v = ins.value[i];
    switch (ins.mode(i)) {
    case Mode::unused:
        break;
    case Mode::local:
        out << '%' << v;
        break;
    case Mode::absolute:
        out << '@' << v;
        break;
    case Mode::indirect:
        out << "[%" << v << ']';
        break;
    case Mode::indirectAbsolute:
        out << "[@" << v << ']';
        break;
    case Mode::immediate:
        if (v < 65536)
            out << '#' << v;
        else
            out << "#0x" << std::hex << v << std::dec;
        break;
    }
}
} // namespace

Image buildImage(const Compilation& compilation, bool optimized) {
    Image image;
    const auto& m = compilation.module;
    image.program = ir::lower(m, optimized);
    image.initializer = compilation.initializer;
    if (image.initializer != ir::none) {
        require(image.initializer < m.functions.size(), "invalid initializer");
        const auto& init = m.functions[image.initializer];
        require(init.result == Type::unit && init.blocks.front().parameters.empty(),
                "initializer must take and return void");
    }
    const auto& entry = m.functions[m.entry];
    image.result = entry.result;
    for (auto param : entry.blocks.front().parameters)
        image.arguments.push_back(entry.nodes[param].type);
    image.systems = m.systems;
    for (const auto& f : m.functions)
        image.names.push_back(f.name);
    checkShape(image, formatLimits);
    return image;
}

void writeImage(std::ostream& out, const Image& image) {
    checkShape(image, formatLimits);
    const auto& p = image.program;
    Writer w{out};
    w.u32(magic);
    w.u32(version);
    w.u32(p.entry);
    w.u32(image.initializer);
    w.u32(p.extensions);
    w.u32(p.code.size());
    w.u32(p.functions.size());
    w.u32(p.globals.size());
    w.u32(image.systems.size());
    w.signature(image.result, image.arguments);
    for (const auto& sys : image.systems) {
        w.text(sys.name);
        w.integer(sys.stable, 1);
        w.signature(sys.result, sys.arguments);
    }
    for (std::size_t i = 0; i < p.functions.size(); ++i) {
        w.u32(p.functions[i].entry);
        w.u32(p.functions[i].slots);
        w.text(image.names[i]);
    }
    for (Word cell : p.globals)
        w.integer(cell, 8);
    for (const auto& ins : p.code) {
        w.integer(tag(opcodes, ins.op), 1);
        for (unsigned i = 0; i < 4; i += 2)
            w.integer(tag(modes, ins.mode(i)) | (tag(modes, ins.mode(i + 1)) << 4), 1);
        w.integer(0, 1);
        w.u32(ins.extra);
        for (Word v : ins.value)
            w.integer(v, 8);
    }
}

Image readImage(std::istream& in, const vm::Options& limits) {
    Reader r{in};
    require(r.u32() == magic, "wrong magic");
    require(r.u32() == version, "unsupported version");
    Image image;
    auto& p = image.program;
    p.entry = r.u32();
    image.initializer = r.u32();
    p.extensions = r.u32();
    const Word code = r.u32(), functions = r.u32(), globals = r.u32(), systems = r.u32();
    require(code <= limits.maxInstructions && functions <= code && p.entry < functions,
            "bad code size or entry");
    require(globals < limits.words && systems <= maxSystems, "bad data or SYS size");
    require(code * 40 + functions * 12 + globals * 8 + systems * 10 <= r.left, "excessive counts");

    // Consume records as they arrive. A truncated stream cannot force
    // reservations for large record counts in its header.
    r.signature(image.result, image.arguments, limits.words);
    for (Word i = 0; i < systems; ++i) {
        auto& sys = image.systems.emplace_back();
        sys.name = r.text();
        const auto stable = r.u8();
        require(stable <= 1, "invalid stable flag");
        sys.stable = stable != 0;
        r.signature(sys.result, sys.arguments, limits.words);
    }
    for (Word i = 0; i < functions; ++i) {
        p.functions.push_back({r.u32(), r.u32()});
        image.names.push_back(r.text());
    }
    for (Word i = 0; i < globals; ++i)
        p.globals.push_back(r.integer(8));
    for (Word i = 0; i < code; ++i) {
        const auto op = decoded(opcodes, r.u8());
        const auto first = r.u8(), second = r.u8();
        require(r.u8() == 0, "reserved byte is nonzero");
        const auto extra = r.u32();
        vm::Operand operands[4];
        for (unsigned j = 0; j < 4; ++j) {
            const auto pair = j < 2 ? first : second;
            const auto mode = decoded(modes, (pair >> (4 * (j % 2))) & 15);
            operands[j] = {mode, r.integer(8)};
        }
        p.code.emplace_back(op, operands[0], operands[1], operands[2], operands[3], extra);
    }
    require(in.peek() == std::char_traits<char>::eof() && in.eof() && !in.bad(),
            "trailing data or I/O error");
    checkShape(image, limits);
    return image;
}

std::string disassemble(const Image& image) {
    checkShape(image, formatLimits);
    const auto& p = image.program;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "entry f" << p.entry;
    if (image.initializer != ir::none) out << ", initializer f" << image.initializer;
    out << ", globals " << p.globals.size() << ", instructions " << p.code.size() << '\n';
    for (std::size_t i = 0; i < image.systems.size(); ++i)
        out << "sys " << i << ' ' << image.systems[i].name << '\n';
    for (std::size_t i = 0; i < p.globals.size(); ++i)
        out << '@' << i + 1 << " = 0x" << std::hex << p.globals[i] << std::dec << '\n';
    std::size_t f = 0;
    for (Index pc = 0; pc < p.code.size(); ++pc) {
        if (f < p.functions.size() && pc == p.functions[f].entry) {
            out << "f" << f << " " << image.names[f] << ", slots " << p.functions[f].slots << '\n';
            ++f;
        }
        const auto& ins = p.code[pc];
        const auto sig = vm::signature(ins.op);
        out << std::setw(6) << pc << "  " << sig.name;
        bool first = true;
        auto sep = [&] { out << (std::exchange(first, false) ? " " : ", "); };
        if (ins.op == Op::CALL || ins.op == Op::SYS) {
            sep();
            if (ins.op == Op::CALL) out << 'f';
            out << ins.extra;
        }
        for (unsigned i = 0; i < sig.count; ++i) {
            sep();
            operand(out, ins, i);
        }
        if (ins.op == Op::JMP || ins.op == Op::JZ || ins.op == Op::JNZ || ins.op == Op::LOP3) {
            sep();
            out << ins.extra;
        }
        out << '\n';
    }
    return out.str();
}
} // namespace advcc
