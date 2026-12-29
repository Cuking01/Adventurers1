#pragma once

#include "vm.hpp"

#include <optional>
#include <stdexcept>
#include <string_view>

namespace adventure::vm {

// Shared by the loader, assembler diagnostics and compiler IR verifier.
// An explicit opcode keeps this independent of enum numbering.
struct Signature {
    std::string_view name;
    unsigned count;
    Index feature = 0;
    bool writes = true; // first operand is a destination
};

constexpr Signature signature(Op op) {
    using enum Op;
    switch (op) {
#define ADV_VM_DATA(op, count, feature) case op: return {#op, count, feature};
#include "computations.inc"
#undef ADV_VM_DATA
    case FILL: return {"FILL", 2, blockFill};
    case LDX: return {"LDX", 4, indexedMemory};
    case STX: return {"STX", 4, indexedMemory, false};
    case LEA: return {"LEA", 2};
    case JMP: return {"JMP", 0, 0, false};
    case JZ: return {"JZ", 1, 0, false};
    case JNZ: return {"JNZ", 1, 0, false};
    case JEQ: return {"JEQ", 2, compareBranch, false};
    case JNE: return {"JNE", 2, compareBranch, false};
    case JSLT: return {"JSLT", 2, compareBranch, false};
    case JULT: return {"JULT", 2, compareBranch, false};
    case JSLE: return {"JSLE", 2, compareBranch, false};
    case JULE: return {"JULE", 2, compareBranch, false};
    case JFEQ: return {"JFEQ", 2, floatBranch, false};
    case JFNE: return {"JFNE", 2, floatBranch, false};
    case JFLT: return {"JFLT", 2, floatBranch, false};
    case JFNLT: return {"JFNLT", 2, floatBranch, false};
    case JFLE: return {"JFLE", 2, floatBranch, false};
    case JFNLE: return {"JFNLE", 2, floatBranch, false};
    case CALL: return {"CALL", 1, 0, false};
    case RET: return {"RET", 0, 0, false};
    case SYS: return {"SYS", 4};
    case GETSP: return {"GETSP", 1};
    case GETBUDGET: return {"GETBUDGET", 1};
    case NOP: return {"NOP", 0, 0, false};
    case TRAP: return {"TRAP", 1, 0, false};
    case CMOV: return {"CMOV", 3, compound};
    case GETPC: return {"GETPC", 1};
    case JMPR: return {"JMPR", 1, 0, false};
    case CALLR: return {"CALLR", 2, 0, false};
    }
    throw std::invalid_argument("unknown VM opcode");
}

// Only scalar computations can be folded or emitted as pure IR expressions.
constexpr bool isComputation(Op op) {
    switch (op) {
#define ADV_VM_DATA(op, count, feature) case Op::op:
#include "computations.inc"
#undef ADV_VM_DATA
        return true;
    default: return false;
    }
}

constexpr bool isConditionalJump(Op op) {
    return op == Op::JZ || op == Op::JNZ || op == Op::JEQ || op == Op::JNE ||
           op == Op::JSLT || op == Op::JULT || op == Op::JSLE || op == Op::JULE ||
           op == Op::JFEQ || op == Op::JFNE || op == Op::JFLT || op == Op::JFNLT ||
           op == Op::JFLE || op == Op::JFNLE;
}

// Field operands are immediate, in cells of 64 bits. Width 64 is literal,
// so zero and any high reserved bits are invalid, not aliases.
constexpr bool usesBitField(Op op) {
    return op == Op::BFE || op == Op::SBFE || op == Op::BFI;
}
constexpr Index fieldPosition(Index control) { return control & 255; }
constexpr Index fieldWidth(Index control) { return control >> 8; }
constexpr Index bitField(Index position, Index width) {
    if (!width || width > 64 || position > 64 - width) throw std::invalid_argument("invalid bit field");
    return position | (width << 8);
}
constexpr bool validComputeControl(Op op, Word control) {
    if (op == Op::GREV) return control <= 63;
    if (op == Op::FRINT) return control <= Index(Rounding::nearestUp);
    if (op == Op::LOP3) return control <= 255;
    if (!usesBitField(op)) return control == 0;
    const Word width = control >> 8;
    return width && width <= 64 && (control & 255) <= 64 - width;
}

// Pure evaluation for compilers and host tools. Uses the same rounding,
// NaN and integer rules as the interpreter. A VM arithmetic fault gives
// nullopt; passing a non-arithmetic instruction is a caller error.
std::optional<Word> evaluate(Op op, Word x, Word y = 0, Word z = 0, Index extra = 0);
} // namespace adventure::vm
