#include "vm.hpp"
#include <stdexcept>
#include <string>

namespace adventure::vm {
namespace {
struct Signature {
    unsigned count;
    Index feature = 0;
    bool writes = true;
};

Signature signature(Op op) {
    using enum Op;
    switch (op) {
    case RET:
    case NOP:
    case JMP: return {0, 0, false};
    case GETPC: return {1};
    case CALLR: return {2, 0, false};
    case JMPR:
    case JZ:
    case JNZ:
    case TRAP:
    case CALL:
    case SYS: return {1, 0, false};
    case MOV:
    case LEA:
    case NEG:
    case NOT:
    case FNEG:
    case I2F:
    case U2F:
    case F2I:
    case F2U: return {2};
    case ADD:
    case SUB:
    case MUL:
    case UDIV:
    case SDIV:
    case UREM:
    case SREM:
    case AND:
    case OR:
    case XOR:
    case SHL:
    case SHR:
    case SAR:
    case FADD:
    case FSUB:
    case FMUL:
    case FDIV:
    case EQ:
    case NE:
    case SLT:
    case ULT:
    case SLE:
    case ULE:
    case FEQ:
    case FLT:
    case FLE: return {3};
    case CMOV: return {3, compound};
    case SEL:
    case IADD3:
    case IMAD:
    case LOP3:
    case FMAD: return {4, compound};
    case SMIN:
    case SMAX:
    case UMIN:
    case UMAX:
    case FMIN:
    case FMAX:
    case FTEST: return {3, numeric};
    case FABS: return {2, numeric};
    case FSQRT: return {2, squareRoot};
    }
    throw std::invalid_argument("unknown VM opcode");
}
} // namespace

void Machine::validate() const {
    using enum Op;
    const auto& p = program_;
    const auto& functions = p.functions;
    if (p.extensions & ~(options_.enabled & allExtensions))
        throw std::invalid_argument("unsupported extensions");
    if (p.code.size() > options_.maxInstructions)
        throw std::invalid_argument("static instruction limit exceeded");
    if (p.globals.size() >= options_.words || p.entry >= functions.size() || functions.front().entry != 0)
        throw std::invalid_argument("invalid program layout");
    for (const auto& sys : calls_)
        if (!sys.invoke || !sys.cost || Word(sys.arguments) + sys.results > options_.words)
            throw std::invalid_argument("invalid system call");

    for (std::size_t f = 0; f < functions.size(); ++f) {
        const auto [start, slots] = functions[f];
        const auto end = f + 1 < functions.size() ? functions[f + 1].entry : p.code.size();
        if (start >= end || end > p.code.size() || slots > options_.words - base())
            throw std::invalid_argument("invalid function layout");
        for (Index pc = start; pc < end; ++pc) {
            auto reject = [pc](const char* why) {
                throw std::invalid_argument("VM pc " + std::to_string(pc) + ": " + why);
            };
            const auto& ins = p.code[pc];
            auto [count, feature, writes] = signature(ins.op);
            if (feature && !(feature & p.extensions)) reject("undeclared extension");
            for (unsigned i = 0; i < 4; ++i) {
                const auto m = ins.mode(i);
                const auto v = ins.value[i];
                if (i >= count) {
                    if (m != Mode::unused || v) reject("extra operand");
                    continue;
                }
                switch (m) {
                case Mode::local:
                case Mode::indirect:
                    if (v >= slots) reject("invalid slot");
                    break;
                case Mode::absolute:
                case Mode::indirectAbsolute:
                    if (!v || v >= options_.words) reject("invalid address");
                    break;
                case Mode::immediate:
                    if (writes && (!i || ins.op == LEA)) reject("expected address");
                    break;
                default: reject("invalid operand mode");
                }
            }
            const auto id = ins.extra;
            const auto offset = ins.value[0];
            switch (ins.op) {
            case CALL:
            case SYS:
                if (ins.mode(0) != Mode::immediate || offset > slots) reject("invalid frame offset");
                if (ins.op == CALL) {
                    if (id >= functions.size()) reject("unknown function");
                } else {
                    if (id >= calls_.size()) reject("unknown system call");
                    const auto& sys = calls_[id];
                    if (Word(sys.arguments) + sys.results > slots - offset) reject("invalid SYS frame");
                }
                break;
            case CALLR:
                if (id || ins.mode(1) != Mode::immediate || ins.value[1] > slots)
                    reject("invalid indirect call");
                break;
            case JMP:
            case JZ:
            case JNZ:
                if (id < start || id >= end) reject("jump outside function");
                break;
            case LOP3:
                if (id > 255) reject("invalid truth table");
                break;
            default:
                if (id) reject("unexpected control field");
            }
            if (pc + 1 == end && ins.op != RET && ins.op != TRAP && ins.op != JMP && ins.op != JMPR)
                reject("fallthrough past end of function");
        }
    }
}
} // namespace adventure::vm
