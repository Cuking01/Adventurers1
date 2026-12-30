#include "opcodes.hpp"
#include <string>
#include <utility>

namespace adventure::vm {
namespace {
void validateCalls(const auto& calls) {
    for (const auto& sys : calls)
        if (bool(sys.invoke) != bool(sys.cost)) throw std::invalid_argument("invalid system call");
}
} // namespace

CallTable::CallTable(std::vector<SharedCall> calls) : calls_(std::move(calls)) {
    validateCalls(calls_);
}

void validate(const Program& p, const Options& options, std::span<const SystemCall> calls) {
    using enum Op;
    const auto& functions = p.functions;
    if (p.extensions & ~(options.enabled & allExtensions))
        throw std::invalid_argument("unsupported extensions");
    if (p.code.size() > options.maxInstructions)
        throw std::invalid_argument("static instruction limit exceeded");
    if (p.globals.size() + Word(globalBase) > options.words || p.entry >= functions.size() ||
        functions.front().entry != 0)
        throw std::invalid_argument("invalid program layout");
    const auto capacity = stackCapacity(p, options);
    if (Word(capacity) + globalBase + p.globals.size() > options.words)
        throw std::invalid_argument("stack exceeds VM memory");
    validateCalls(calls);

    for (std::size_t f = 0; f < functions.size(); ++f) {
        const auto [start, slots] = functions[f];
        const auto end = f + 1 < functions.size() ? functions[f + 1].entry : p.code.size();
        if (start >= end || end > p.code.size())
            throw std::invalid_argument("invalid function layout");
        if (slots > capacity)
            throw std::invalid_argument("VM function " + std::to_string(f) + " needs " +
                                        std::to_string(slots) + " stack cells, capacity is " +
                                        std::to_string(capacity));
        for (Index pc = start; pc < end; ++pc) {
            auto reject = [pc](const char* why) {
                throw std::invalid_argument("VM pc " + std::to_string(pc) + ": " + why);
            };
            const auto& ins = p.code[pc];
            const auto [name, count, feature, writes] = signature(ins.op);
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
                    if (!v || v >= options.words) reject("invalid address");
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
            case FILL:
                if (id < 2 || id > maxFill) reject("invalid fill width");
                if (ins.mode(0) == Mode::local && id > slots - offset) reject("fill outside frame");
                if (ins.mode(0) == Mode::absolute && id > options.words - offset) reject("fill outside memory");
                break;
            case CALL:
                if (ins.mode(0) != Mode::immediate || offset > slots) reject("invalid frame offset");
                if (id >= functions.size()) reject("unknown function");
                break;
            case CALLR:
                if (id || ins.mode(1) != Mode::immediate || ins.value[1] > slots)
                    reject("invalid indirect call");
                break;
            default:
                if (ins.op == JMP || isConditionalJump(ins.op)) {
                    if (id < start || id >= end) reject("jump outside function");
                } else if (!validComputeControl(ins.op, id)) {
                    reject("invalid instruction control field");
                }
            }
            if (pc + 1 == end && ins.op != RET && ins.op != TRAP && ins.op != JMP && ins.op != JMPR)
                reject("fallthrough past end of function");
        }
    }
}
} // namespace adventure::vm
