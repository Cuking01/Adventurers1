#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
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
    CALLR,
    GETSP,
    GETBUDGET,
    POPCNT,
    CLZ,
    CTZ,
    ROTL,
    ROTR,
    BFE,
    SBFE,
    BFI,
    BSET,
    BCLR,
    BTOG,
    BTEST,
    BLSR,
    BLSI,
    JEQ,
    JNE,
    JSLT,
    JULT,
    JSLE,
    JULE,
    GREV,
    FRINT,
    FILL,
    JFEQ,
    JFNE,
    JFLT,
    JFNLT,
    JFLE,
    JFNLE,
    LDX,
    STX
};

// FRINT control field. The last two modes differ only on negative ties.
enum class Rounding : Index { towardZero = 0, down = 1, up = 2, nearestAway = 3, nearestUp = 4 };

enum Extension : Index {
    compound = 1, numeric = 2, squareRoot = 4, bitOps = 8, compareBranch = 16, permutation = 32,
    integralRounding = 64, blockFill = 128, floatBranch = 256, indexedMemory = 512
};
inline constexpr Index allExtensions =
    compound | numeric | squareRoot | bitOps | compareBranch | permutation | integralRounding | blockFill |
    floatBranch | indexedMemory;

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

// In-memory representation only. extra holds a PC, function index, truth table or operation control.
// CALL takes a static frame offset in operand 0.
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
    static constexpr Instruction branch(Op op, Operand a, Operand b, Index pc) {
        return {op, a, b, {}, {}, pc};
    }
    static constexpr Instruction call(Index id, Index offset) {
        return {Op::CALL, imm(offset), {}, {}, {}, id};
    }
    static constexpr Instruction callIndirect(Operand pointer, Index offset) {
        return {Op::CALLR, pointer, imm(offset)};
    }
    static constexpr Instruction sys(Operand status, Operand id, Operand buffer, Operand count) {
        return {Op::SYS, status, id, buffer, count};
    }
};

static_assert(sizeof(Instruction) == 40);

struct Function {
    Index entry;
    Index slots;
};

// Numeric order follows major.minor.patch. Never serialize the host struct.
struct Version {
    std::uint8_t major, minor;
    std::uint16_t patch;

    constexpr Index packed() const {
        return (Index(major) << 24) | (Index(minor) << 16) | patch;
    }
    static constexpr Version unpack(Index value) {
        return {std::uint8_t(value >> 24), std::uint8_t(value >> 16), std::uint16_t(value)};
    }
    constexpr bool operator==(const Version&) const = default;
};

inline constexpr Index abiVersion = Version{0, 0, 2}.packed();
inline constexpr Index globalBase = 64;
inline constexpr Index maxFill = 8;
enum class Metadata : Index {
    version = 1,
    memorySize,
    globalBegin,
    globalEnd,
    stackBegin,
    stackEnd,
    heapBegin,
    heapEnd,
    codeSize
};

struct Program {
    std::vector<Instruction> code;
    std::vector<Function> functions; // Ordered by PC, starting at 0.
    std::vector<Word> globals;       // Loaded at globalBase.
    Index entry = 0;                 // Function index.
    Index extensions = 0;
    Index stackWords = 0; // Zero uses the default fixed stack, up to 512 cells.
};

struct Options {
    Index words = 8192;
    Index budget = 100000;          // Per decision.
    Index maxInstructions = 16384;  // Entire linked program, including unreachable code.
    Index enabled = allExtensions;
    bool debug = false;
};

// A handler may reject a script contract violation explicitly. Other
// exceptions are host failures and must never award a win to the opponent.
struct RejectCall {};
struct SystemCall {
    // The vector index is the SYS number. Empty entries are unregistered.
    std::function<Word(std::span<const Word>)> cost;
    std::function<Word(std::span<Word>)> invoke;
};

// Stateless handlers can be registered once for many machines. The first
// argument is the host context supplied to the individual Machine.
struct SharedCall {
    Word (*cost)(const void*, std::span<const Word>) = nullptr;
    Word (*invoke)(void*, std::span<Word>) = nullptr;
};

class CallTable {
  public:
    // Validate once, including sparse tables. An empty slot is unregistered.
    explicit CallTable(std::vector<SharedCall> calls);

  private:
    friend class Machine;
    const std::vector<SharedCall> calls_;
};

// Called only after validating the global region.
inline Index stackCapacity(const Program& program, const Options& options) {
    Index available = options.words - globalBase - Index(program.globals.size());
    return program.stackWords ? program.stackWords : (available < 512 ? available : 512);
}

enum class Fault {
    none,
    budget,
    address,
    stack,
    divideByZero,
    conversion,
    trap,
    system,
    reentry,
    jumpTarget,
    functionPointer,
    host
};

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
    // Owns a reference to the table. The host keeps context alive for all calls.
    Machine(Program program, Options options, std::shared_ptr<const CallTable> table, void* context);
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    // Entry inputs/outputs follow the host's ABI. Ignore outputs on failure.
    std::span<Word> entryFrame();
    std::span<const Word> memory() const { return memory_; }
    const std::optional<Result>& failure() const { return failure_; }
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
    std::shared_ptr<const CallTable> table_;
    void* context_ = nullptr;
    std::vector<Word> memory_;
    Index stackEnd_{};
    std::optional<Result> failure_;
    std::vector<Return> stack_;
    bool running_ = false;
    Index base() const { return Index(program_.globals.size() + globalBase); }
};
} // namespace adventure::vm
