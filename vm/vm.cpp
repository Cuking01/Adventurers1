#include "opcodes.hpp"
#include "floating.hpp"
#include <algorithm>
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

Word calculate(Op op, Word x, Word y, Word z, Index extra) {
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
    std::copy(program_.globals.begin(), program_.globals.end(), memory_.begin() + 1);
    for (const auto& sys : calls_)
        if (sys.results > output_.size()) output_.resize(sys.results);
}

std::span<Word> Machine::entryFrame() {
    return std::span(memory_).subspan(base(), program_.functions[program_.entry].slots);
}

Result Machine::execute() {
    return invoke(program_.entry, options_.budget);
}

Result Machine::invoke(Index function, Index budget) {
    using enum Op;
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
    Word trapCode = 0;
    auto* const data = memory_.data();

    // Validation proves all direct accesses in any admitted frame. Only pointers
    // read from live VM memory require a dynamic address check.
    auto address = [&](Mode mode, Word v) -> Word {
        if (mode == Mode::local) return frame + v;
        if (mode == Mode::absolute) return v;
        const Word a = data[mode == Mode::indirect ? frame + v : v];
        if (!a || a >= options_.words) throw Fault::address;
        return a;
    };

    try {
        for (;;) {
            const auto& ins = program_.code[pc];
            const auto& v = ins.value;
            const auto id = ins.extra;
            const auto fee = ins.op == SYS ? calls_[id].cost : 1u;
            if (remaining < fee) throw Fault::budget;
            remaining -= fee;
            auto read = [&](unsigned i) -> Word {
                const auto m = ins.mode(i);
                if (m == Mode::immediate) return v[i];
                if (m == Mode::unused) return 0;
                return data[address(m, v[i])];
            };
            switch (ins.op) {
            case NOP: ++pc; break;
            case TRAP: trapCode = read(0); throw Fault::trap;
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
                if (next + fn.slots > options_.words) throw Fault::stack;
                stack_.push_back({pc + 1, frame, function});
                function = callee;
                frame = Index(next);
                pc = fn.entry;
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
                const auto& sys = calls_[id];
                auto* dest = data + frame + v[0];
                auto out = std::span(output_).first(sys.results);
                std::fill(out.begin(), out.end(), 0);
                bool ok = false;
                try {
                    detail::Environment guard;
                    ok = sys.invoke({dest + sys.results, sys.arguments}, out);
                } catch (...) {
                    throw Fault::system;
                }
                if (!ok) throw Fault::system;
                std::copy(out.begin(), out.end(), dest);
                ++pc;
                break;
            }
            default: {
                const Word dest = address(ins.mode(0), v[0]);
                const Word x = ins.op == LEA ? address(ins.mode(1), v[1]) : read(1);
                const Word y = read(2);
                const Word z = read(3);
                if (ins.op == CMOV) {
                    if (x) data[dest] = y;
                } else
                    data[dest] = calculate(ins.op, x, y, z, id);
                ++pc;
            }
            }
        }
    } catch (Fault fault) {
        Result r{fault, pc, remaining, trapCode};
        if (options_.debug)
            for (auto frame : stack_)
                r.returns.push_back(frame.pc);
        return r;
    }
}
} // namespace adventure::vm
