#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace adventure::vm {
using Word = std::uint64_t;
using Index = std::uint32_t;

enum class Op : std::uint8_t {
    MOV,
    LEA,
    ADD,
    SUB,
    MUL,
    NEG,
    UDIV,
    SDIV,
    UREM,
    SREM,
    AND,
    OR,
    XOR,
    NOT,
    SHL,
    SHR,
    SAR,
    FADD,
    FSUB,
    FMUL,
    FDIV,
    FNEG,
    I2F,
    U2F,
    F2I,
    F2U,
    EQ,
    NE,
    SLT,
    ULT,
    SLE,
    ULE,
    FEQ,
    FLT,
    FLE,
    JMP,
    JZ,
    JNZ,
    CALL,
    RET,
    SYS,
    NOP,
    TRAP,
    CMOV,
    SEL,
    IADD3,
    IMAD,
    LOP3,
    FMAD,
    SMIN,
    SMAX,
    UMIN,
    UMAX,
    FMIN,
    FMAX,
    FABS,
    FTEST,
    FSQRT,
    GETPC,
    JMPR,
    CALLR
};

enum Extension : Index { compound = 1, numeric = 2, squareRoot = 4 };
inline constexpr Index allExtensions = compound | numeric | squareRoot;

enum class Mode : std::uint8_t { unused, local, indirect, absolute, indirectAbsolute, immediate };
struct Operand {
    Mode mode{};
    Word value{};
};
constexpr Operand local(Word slot) { return {Mode::local, slot}; }
constexpr Operand indirect(Word slot) { return {Mode::indirect, slot}; }
constexpr Operand absolute(Word address) { return {Mode::absolute, address}; }
constexpr Operand indirectAbsolute(Word address) { return {Mode::indirectAbsolute, address}; }
constexpr Operand imm(Word value) { return {Mode::immediate, value}; }
constexpr Operand fp(double value) { return imm(std::bit_cast<Word>(value)); }

// In-memory representation only. extra holds a PC, function/SYS index or LOP3 table.
// CALL and SYS take a static frame offset in operand 0.
struct Instruction {
    // Preserve invalid mode tags for rejection instead of silently truncating them.
    static constexpr unsigned tag(Mode m) { return unsigned(m) <= 15 ? unsigned(m) : 15; }
    Op op;
    std::uint8_t modes01, modes23;
    constexpr Mode mode(unsigned i) const {
        return Mode(((i < 2 ? modes01 : modes23) >> (4 * (i % 2))) & 15);
    }
    Index extra;
    std::array<Word, 4> value;

    constexpr Instruction(Op op, Operand a = {}, Operand b = {}, Operand c = {}, Operand d = {},
                          Index extra = 0)
        : op(op), modes01(tag(a.mode) | (tag(b.mode) << 4)), modes23(tag(c.mode) | (tag(d.mode) << 4)),
          extra(extra), value{a.value, b.value, c.value, d.value} {}

    static constexpr Instruction jump(Index pc) { return {Op::JMP, {}, {}, {}, {}, pc}; }
    static constexpr Instruction branch(Op op, Operand c, Index pc) { return {op, c, {}, {}, {}, pc}; }
    static constexpr Instruction call(Index id, Index offset) {
        return {Op::CALL, imm(offset), {}, {}, {}, id};
    }
    static constexpr Instruction callIndirect(Operand pointer, Index offset) {
        return {Op::CALLR, pointer, imm(offset)};
    }
    static constexpr Instruction sys(Index id, Index offset) {
        return {Op::SYS, imm(offset), {}, {}, {}, id};
    }
};

static_assert(sizeof(Instruction) == 40);

struct Function {
    Index entry;
    Index slots;
};

struct Program {
    std::vector<Instruction> code;
    std::vector<Function> functions; // Ordered by PC, starting at 0.
    std::vector<Word> globals;       // Loaded at address 1.
    Index entry = 0;                 // Function index.
    Index extensions = 0;
};

struct Options {
    Index words = 8192;
    Index budget = 100000;          // Per decision.
    Index maxInstructions = 16384;  // Entire linked program, including unreachable code.
    Index enabled = allExtensions;
    bool debug = false;
};

struct SystemCall {
    Index arguments;
    Index results;
    Index cost; // Total instruction cost, at least one.
    // Trusted host code. Return false to reject. Only successful calls commit output.
    std::function<bool(std::span<const Word>, std::span<Word>)> invoke;
};

enum class Fault { none, budget, address, stack, divideByZero, conversion, trap, system, reentry, jumpTarget, functionPointer };

struct Result {
    Fault fault;
    Index pc;
    Index remaining;
    Word trapCode = 0;
    std::vector<Index> returns{}; // Outermost first, only on error with debug enabled.
    explicit operator bool() const { return fault == Fault::none; }
};

// Validate program layout and host bindings without allocating guest memory.
void validate(const Program& program, const Options& options, std::span<const SystemCall> calls);

class Machine {
  public:
    // Throws invalid_argument for malformed programs, unsupported features or invalid bindings.
    explicit Machine(Program program, Options options = {}, std::vector<SystemCall> calls = {});
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    // Entry inputs/outputs follow the host's ABI. Ignore outputs on failure.
    std::span<Word> entryFrame();
    std::span<const Word> memory() const { return memory_; }
    [[nodiscard]] Result execute();
    // A host may run a separate initializer over the same memory. The caller
    // owns phase policy and ABI, including setting up any arguments.
    [[nodiscard]] Result invoke(Index function, Index budget);

  private:
    struct Return {
        Index pc, fp, function;
    };
    Program program_;
    Options options_;
    std::vector<SystemCall> calls_;
    std::vector<Word> memory_, output_;
    std::vector<Return> stack_;
    bool running_ = false;
    Index base() const { return Index(program_.globals.size() + 1); }
};
} // namespace adventure::vm
