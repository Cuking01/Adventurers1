#include "opcodes.hpp"
#include "floating.hpp"
#ifdef ADV_VM_TRACE
#include "trace.hpp"
thread_local adventure::vm::Trace* adventure::vm::Trace::current = nullptr;
#endif
#include <algorithm>
#include <type_traits>
#include <utility>

namespace adventure::vm {
namespace {
using namespace detail;
using Signed = std::int64_t;
constexpr Word mask(bool condition) { return Word{0} - Word(condition); }

// Shannon expansion of the 8-bit truth table over all 64 lanes at once.
Word logic(Word a, Word b, Word c, Index table) {
    auto pair = [&](unsigned i) { return (mask(table & (1u << i)) & ~c) | (mask(table & (2u << i)) & c); };
    const Word low = (pair(0) & ~b) | (pair(2) & b);
    const Word high = (pair(4) & ~b) | (pair(6) & b);
    return (low & ~a) | (high & a);
}

// XOR the bit index with the control word. The six independent stages
// commute. The three widest together are an octet reversal.
template<unsigned N>
constexpr Word exchange(Word x) {
    constexpr Word low = ~Word{0} / ((Word{1} << N) + 1);
    return ((x & low) << N) | ((x >> N) & low);
}

Word reverseGroups(Word x, Index control) {
    if (control == 63) return std::byteswap(exchange<4>(exchange<2>(exchange<1>(x))));
    if (control & 1) x = exchange<1>(x);
    if (control & 2) x = exchange<2>(x);
    if (control & 4) x = exchange<4>(x);
    if (control == 56) return std::byteswap(x);
    if (control & 8) x = exchange<8>(x);
    if (control & 16) x = exchange<16>(x);
    if (control & 32) x = std::rotl(x, 32);
    return x;
}

#if __has_cpp_attribute(gnu::noinline)
[[gnu::noinline]]
#endif
void fillCells(Word* dest, Index count, Word value) {
    std::fill_n(dest, count, value);
}

// Round the magnitude using integer cells. The operation is independent
// of host libm and retains both the sign of zero and all NaN payload bits.
// Keep this uncommon operation out of the main dispatch loop.
#if __has_cpp_attribute(gnu::noinline)
[[gnu::noinline]]
#endif
Word roundIntegral(Word x, Rounding mode) {
    constexpr Word one = 0x3ff0000000000000ULL;
    constexpr Word half = 0x3fe0000000000000ULL;
    const Word magnitude = x & ~sign;
    const Word exponent = magnitude >> 52;
    if (!magnitude || exponent >= 1023 + 52) return x;
    const bool negative = (x & sign) != 0;
    const bool away = mode == (negative ? Rounding::down : Rounding::up);
    const bool nearest = mode == Rounding::nearestAway || mode == Rounding::nearestUp;
    const bool tiesToZero = negative && mode == Rounding::nearestUp;
    if (exponent < 1023) {
        const bool grow = away || (nearest && magnitude >= half + tiesToZero);
        return (x & sign) | (grow ? one : 0);
    }
    // The low 1..52 bits encode the fractional part. Bias by half a
    // unit for nearest, one bit less to keep a negative tie closer to zero.
    const Word unit = Word{1} << (1023 + 52 - exponent);
    const Word bias = nearest ? (unit >> 1) - tiesToZero : away ? unit - 1 : 0;
    return (x + bias) & -unit;
}

// Both the VM loader and evaluate() validate the control word first.
constexpr Word fieldMask(Index control) { return ~Word{0} >> (64 - fieldWidth(control)); }

// Constant folding passes a dynamic Op. Interpreter cases pass an
// integral_constant so the compiler can fold the inner switch completely.
template<class Opcode>
Word calculate(Opcode op, Word x, Word y, Word z, Index extra) {
    using enum Op;
    switch (op) {
    case MOV:
    case LEA: return x;
    case ADD: return x + y;
    case SUB: return x - y;
    case MUL: return x * y;
    case NEG: return -x;
    case IADD3: return x + y + z;
    case IMAD: return x * y + z;
    case UDIV:
    case UREM:
    case SDIV:
    case SREM:
        if (!y) throw Fault::divideByZero;
        if (op == UDIV) return x / y;
        if (op == UREM) return x % y;
        if (x == sign && y == ~Word{0}) return op == SDIV ? sign : 0;
        return op == SDIV ? Signed(x) / Signed(y) : Signed(x) % Signed(y);
    case AND: return x & y;
    case OR: return x | y;
    case XOR: return x ^ y;
    case NOT: return ~x;
    case SHL: return x << (y & 63);
    case SHR: return x >> (y & 63);
    case SAR: return Signed(x) >> (y & 63);
    case POPCNT: return std::popcount(x);
    case CLZ: return std::countl_zero(x);
    case CTZ: return std::countr_zero(x);
    case ROTL: return std::rotl(x, int(y & 63));
    case ROTR: return std::rotr(x, int(y & 63));
    case BFE: return (x >> fieldPosition(extra)) & fieldMask(extra);
    case BSET: return x | (Word{1} << (y & 63));
    case BCLR: return x & ~(Word{1} << (y & 63));
    case BTOG: return x ^ (Word{1} << (y & 63));
    case BTEST: return mask((x >> (y & 63)) & 1);
    case BLSR: return x & (x - 1);
    case BLSI: return x & -x;
    case GREV: return reverseGroups(x, extra);
    case SBFE: {
        const auto shift = 64 - fieldWidth(extra);
        return Signed(x << (shift - fieldPosition(extra))) >> shift;
    }
    case BFI: {
        const auto pos = fieldPosition(extra);
        const auto bits = fieldMask(extra) << pos;
        return (x & ~bits) | ((y << pos) & bits);
    }
    case LOP3: return logic(x, y, z, extra);
    case SMIN: return std::min(Signed(x), Signed(y));
    case SMAX: return std::max(Signed(x), Signed(y));
    case UMIN: return std::min(x, y);
    case UMAX: return std::max(x, y);
    case EQ: return mask(x == y);
    case NE: return mask(x != y);
    case SLT: return mask(Signed(x) < Signed(y));
    case ULT: return mask(x < y);
    case SLE: return mask(Signed(x) <= Signed(y));
    case ULE: return mask(x <= y);
    case SEL: return x ? y : z;
    case FNEG: return x ^ sign;
    case FABS: return x & ~sign;
    case FRINT: return roundIntegral(x, Rounding(extra));
    case FTEST: return mask(classification(x) & y);
    case FADD: return rounded(real(x) + real(y));
    case FSUB: return rounded(real(x) - real(y));
    case FMUL: return rounded(real(x) * real(y));
    case FDIV: return rounded(real(x) / real(y));
    case FMAD: return rounded(real(x) * real(y) + real(z)); // built with contraction disabled
    case FSQRT: return rounded(std::sqrt(real(x)));
    case FMIN:
    case FMAX: return minmax(x, y, op == FMIN);
    case FEQ: return mask(real(x) == real(y));
    case FLT: return mask(real(x) < real(y));
    case FLE: return mask(real(x) <= real(y));
    case I2F: return rounded(double(Signed(x)));
    case U2F: return rounded(double(x));
    case F2I:
        if (!(real(x) >= -0x1p63 && real(x) < 0x1p63)) throw Fault::conversion;
        return Signed(real(x));
    case F2U:
        if (!(real(x) > -1.0 && real(x) < 0x1p64)) throw Fault::conversion;
        return Word(real(x));
    default: throw std::logic_error("not a data instruction");
    }
}
} // namespace

std::optional<Word> evaluate(Op op, Word x, Word y, Word z, Index extra) {
    if (!validComputeControl(op, extra)) throw std::invalid_argument("invalid compute control");
    detail::Environment environment;
    try {
        return calculate(op, x, y, z, extra);
    } catch (Fault) {
        return std::nullopt;
    }
}

Machine::Machine(Program program, Options options, std::vector<SystemCall> calls)
    : program_(std::move(program)), options_(options), calls_(std::move(calls)) {
    validate(program_, options_, calls_);
    memory_.resize(options_.words);
    stackEnd_ = base() + stackCapacity(program_, options_);
    auto set = [&](Metadata key, Word value) { memory_[Index(key)] = value; };
    set(Metadata::version, abiVersion);
    set(Metadata::memorySize, options_.words);
    set(Metadata::globalBegin, globalBase);
    set(Metadata::globalEnd, base());
    set(Metadata::stackBegin, base());
    set(Metadata::stackEnd, stackEnd_);
    set(Metadata::heapBegin, stackEnd_);
    set(Metadata::heapEnd, options_.words);
    set(Metadata::codeSize, program_.code.size());
    std::copy(program_.globals.begin(), program_.globals.end(), memory_.begin() + globalBase);
}

Machine::Machine(Program program, Options options, std::shared_ptr<const CallTable> table, void* context)
    : Machine(std::move(program), options) {
    if (!table) throw std::invalid_argument("missing system call table");
    table_ = std::move(table);
    context_ = context;
}

std::span<Word> Machine::entryFrame() {
    return std::span(memory_).subspan(base(), program_.functions[program_.entry].slots);
}

Result Machine::execute() {
    return invoke(program_.entry, options_.budget);
}

Result Machine::invoke(Index function, Index budget) {
    using enum Op;
    if (failure_) return *failure_;
    if (running_) return {Fault::reentry, 0, 0};
    running_ = true;
    struct Reset {
        Machine& vm;
        ~Reset() {
            vm.stack_.clear();
            vm.running_ = false;
        }
    } reset{*this};
    detail::Environment environment;
    const auto& functions = program_.functions;
    Index pc = functions.at(function).entry;
    Index frame = base();
    Index remaining = budget;
#ifdef ADV_VM_TRACE
    // A host callback may run a separate machine with unrelated code and
    // function indices. Do not attribute its instructions to this image.
    struct RestoreTrace {
        Trace* observer;
        ~RestoreTrace() { Trace::current = observer; }
    } restoreTrace{std::exchange(Trace::current, nullptr)};
    auto* trace = restoreTrace.observer;
    if (trace) trace->enter(function, 1, functions[function].slots);
#endif
    Word trapCode = 0;
    auto* const data = memory_.data();
    const Word words = options_.words;

    // Even one outlined case can make GCC materialize the captures on
    // the stack before every dispatch. Keep the helpers local to the
    // instruction so frame and data can stay in registers across cases.
#if defined(__OPTIMIZE__) && __has_cpp_attribute(gnu::always_inline)
#define ADV_VM_INLINE [[gnu::always_inline]]
#else
#define ADV_VM_INLINE
#endif

    try {
        for (;;) {
            const auto& ins = program_.code[pc];
            const auto& v = ins.value;
            const auto id = ins.extra;
            if (!remaining) throw Fault::budget;
#ifdef ADV_VM_TRACE
            if (trace) trace->step(pc);
#endif
            if (ins.op != SYS) --remaining;
            // Validation proves direct accesses in each admitted frame.
            // For pointers and indexed addresses use a single unsigned
            // range check for [1, words). Zero wraps to the largest Word.
            auto address = [frame, words, data] ADV_VM_INLINE (Mode mode, Word offset) -> Word {
                if (mode == Mode::local) return frame + offset;
                if (mode == Mode::absolute) return offset;
                const Word a = data[mode == Mode::indirect ? frame + offset : offset];
                if (a - 1 >= words - 1) throw Fault::address;
                return a;
            };
            auto read = [&ins, &v, &address, data] ADV_VM_INLINE (unsigned i) -> Word {
                const auto m = ins.mode(i);
                if (m == Mode::unused) return 0;
                if (m == Mode::immediate) return v[i];
                return data[address(m, v[i])];
            };
            // Validation requires exactly these operands. Evaluate every
            // declared source (including both SEL arms) before the write.
            // Keep updates to pc in the switch. Capturing it by reference
            // here can force a spill and reload on every dispatch on ARM64.
            auto compute = [&]<Op op> ADV_VM_INLINE (std::integral_constant<Op, op> tag) {
                constexpr auto count = signature(op).count;
                const Word dest = address(ins.mode(0), v[0]);
                const Word x = read(1);
                const Word y = count >= 3 ? read(2) : 0;
                const Word z = count == 4 ? read(3) : 0;
                data[dest] = calculate(tag, x, y, z, id);
            };
            auto test = [&read]<Op op> ADV_VM_INLINE (std::integral_constant<Op, op> tag) {
                const Word x = read(0), y = read(1);
                return bool(calculate(tag, x, y, 0, 0));
            };
            auto indexed = [&] ADV_VM_INLINE (unsigned first) {
                const Word x = read(first), y = read(first + 1), z = read(first + 2);
                const Word cell = x + y + z;
                if (cell - 1 >= words - 1) throw Fault::address;
                return cell;
            };
#undef ADV_VM_INLINE
            switch (ins.op) {
            case NOP: ++pc; break;
            case LDX: {
                const Word dest = address(ins.mode(0), v[0]);
                data[dest] = data[indexed(1)];
                ++pc;
                break;
            }
            case STX: {
                const Word dest = indexed(0);
                data[dest] = read(3);
                ++pc;
                break;
            }
            case FILL: {
                const Word dest = address(ins.mode(0), v[0]);
                if (id > options_.words - dest) throw Fault::address;
                const Word value = read(1);
                fillCells(data + dest, id, value);
                ++pc;
                break;
            }
            case TRAP: trapCode = read(0); throw Fault::trap;
            case GETSP:
                data[address(ins.mode(0), v[0])] = frame + functions[function].slots;
                ++pc;
                break;
            case GETBUDGET:
                data[address(ins.mode(0), v[0])] = remaining;
                ++pc;
                break;
            case GETPC: data[address(ins.mode(0), v[0])] = pc; ++pc; break;
            case JMP: pc = id; break;
            case JMPR: {
                const Word target = read(0);
                const auto end = function + 1 < functions.size() ? functions[function + 1].entry
                                                                 : program_.code.size();
                if (target < functions[function].entry || target >= end) throw Fault::jumpTarget;
                pc = Index(target);
                break;
            }
            case JZ:
            case JNZ: pc = ((read(0) == 0) == (ins.op == JZ)) ? id : pc + 1; break;
            case JEQ: pc = test(std::integral_constant<Op, EQ>{}) ? id : pc + 1; break;
            case JNE: pc = test(std::integral_constant<Op, NE>{}) ? id : pc + 1; break;
            case JSLT: pc = test(std::integral_constant<Op, SLT>{}) ? id : pc + 1; break;
            case JULT: pc = test(std::integral_constant<Op, ULT>{}) ? id : pc + 1; break;
            case JSLE: pc = test(std::integral_constant<Op, SLE>{}) ? id : pc + 1; break;
            case JULE: pc = test(std::integral_constant<Op, ULE>{}) ? id : pc + 1; break;
            case JFEQ: pc = test(std::integral_constant<Op, FEQ>{}) ? id : pc + 1; break;
            case JFNE: pc = !test(std::integral_constant<Op, FEQ>{}) ? id : pc + 1; break;
            case JFLT: pc = test(std::integral_constant<Op, FLT>{}) ? id : pc + 1; break;
            case JFNLT: pc = !test(std::integral_constant<Op, FLT>{}) ? id : pc + 1; break;
            case JFLE: pc = test(std::integral_constant<Op, FLE>{}) ? id : pc + 1; break;
            case JFNLE: pc = !test(std::integral_constant<Op, FLE>{}) ? id : pc + 1; break;
            case CALL:
            case CALLR: {
                Index callee = id;
                if (ins.op == CALLR) {
                    const Word pointer = read(0);
                    if (!pointer || pointer > functions.size()) throw Fault::functionPointer;
                    callee = Index(pointer - 1);
                }
                const auto& fn = functions[callee];
                const auto next = frame + v[ins.op == CALLR ? 1 : 0];
                if (next + fn.slots > stackEnd_) throw Fault::stack;
                stack_.push_back({pc + 1, frame, function});
                function = callee;
                frame = Index(next);
                pc = fn.entry;
#ifdef ADV_VM_TRACE
                if (trace) trace->enter(function, Index(stack_.size()) + 1, frame - base() + fn.slots);
#endif
                break;
            }
            case RET:
                if (stack_.empty()) return {Fault::none, pc, remaining};
                pc = stack_.back().pc;
                frame = stack_.back().fp;
                function = stack_.back().function;
                stack_.pop_back();
                break;
            case SYS: {
                // Capture the destination and inputs before the callback can
                // change memory, including an indirect destination pointer.
                const Word dest = address(ins.mode(0), v[0]);
                const Word number = read(1), start = read(2), count = read(3);
                const SharedCall* shared = nullptr;
                if (table_) {
                    const auto& calls = table_->calls_;
                    if (number >= calls.size() || !calls[number].invoke) throw Fault::system;
                    shared = &calls[number];
                } else if (number >= calls_.size() || !calls_[number].invoke) {
                    throw Fault::system;
                }
                if ((!start && count) || start > options_.words || count > options_.words - start)
                    throw Fault::address;
                auto buffer = std::span(memory_).subspan(start, count);
                Word fee;
                try {
                    detail::Environment guard;
                    fee = shared ? shared->cost(context_, buffer) : calls_[number].cost(buffer);
                } catch (...) {
                    throw Fault::host;
                }
                if (!fee) throw Fault::host;
                if (fee > remaining) throw Fault::budget;
                remaining -= Index(fee);
                try {
                    detail::Environment guard;
#ifdef ADV_VM_TRACE
                    if (trace) trace->beforeSystem(number, fee, buffer);
#endif
                    const auto result = shared ? shared->invoke(context_, buffer) : calls_[number].invoke(buffer);
#ifdef ADV_VM_TRACE
                    if (trace) trace->afterSystem(result, buffer);
#endif
                    data[dest] = result;
                } catch (RejectCall) {
                    throw Fault::system;
                } catch (...) {
                    throw Fault::host;
                }
                ++pc;
                break;
            }
            case LEA: {
                const Word dest = address(ins.mode(0), v[0]);
                data[dest] = address(ins.mode(1), v[1]);
                ++pc;
                break;
            }
            case CMOV: {
                const Word dest = address(ins.mode(0), v[0]);
                const Word condition = read(1), value = read(2);
                if (condition) data[dest] = value;
                ++pc;
                break;
            }
#define ADV_VM_DATA(op, count, feature) case op: compute(std::integral_constant<Op, op>{}); ++pc; break;
#include "computations.inc"
#undef ADV_VM_DATA
            }
        }
    } catch (Fault fault) {
        Result r{fault, pc, remaining, trapCode};
        if (options_.debug)
            for (auto frame : stack_)
                r.returns.push_back(frame.pc);
        failure_ = std::move(r);
        return *failure_;
    }
}
} // namespace adventure::vm
