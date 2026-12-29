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
    case MOV: return {"MOV", 2};
    case LEA: return {"LEA", 2};
    case ADD: return {"ADD", 3};
    case SUB: return {"SUB", 3};
    case MUL: return {"MUL", 3};
    case NEG: return {"NEG", 2};
    case UDIV: return {"UDIV", 3};
    case SDIV: return {"SDIV", 3};
    case UREM: return {"UREM", 3};
    case SREM: return {"SREM", 3};
    case AND: return {"AND", 3};
    case OR: return {"OR", 3};
    case XOR: return {"XOR", 3};
    case NOT: return {"NOT", 2};
    case SHL: return {"SHL", 3};
    case SHR: return {"SHR", 3};
    case SAR: return {"SAR", 3};
    case FADD: return {"FADD", 3};
    case FSUB: return {"FSUB", 3};
    case FMUL: return {"FMUL", 3};
    case FDIV: return {"FDIV", 3};
    case FNEG: return {"FNEG", 2};
    case I2F: return {"I2F", 2};
    case U2F: return {"U2F", 2};
    case F2I: return {"F2I", 2};
    case F2U: return {"F2U", 2};
    case EQ: return {"EQ", 3};
    case NE: return {"NE", 3};
    case SLT: return {"SLT", 3};
    case ULT: return {"ULT", 3};
    case SLE: return {"SLE", 3};
    case ULE: return {"ULE", 3};
    case FEQ: return {"FEQ", 3};
    case FLT: return {"FLT", 3};
    case FLE: return {"FLE", 3};
    case JMP: return {"JMP", 0, 0, false};
    case JZ: return {"JZ", 1, 0, false};
    case JNZ: return {"JNZ", 1, 0, false};
    case CALL: return {"CALL", 1, 0, false};
    case RET: return {"RET", 0, 0, false};
    case SYS:
        return {"SYS", 4};
    case GETSP:
        return {"GETSP", 1};
    case GETBUDGET:
        return {"GETBUDGET", 1};
    case NOP: return {"NOP", 0, 0, false};
    case TRAP: return {"TRAP", 1, 0, false};
    case CMOV: return {"CMOV", 3, compound};
    case SEL: return {"SEL", 4, compound};
    case IADD3: return {"IADD3", 4, compound};
    case IMAD: return {"IMAD", 4, compound};
    case LOP3: return {"LOP3", 4, compound};
    case FMAD: return {"FMAD", 4, compound};
    case SMIN: return {"SMIN", 3, numeric};
    case SMAX: return {"SMAX", 3, numeric};
    case UMIN: return {"UMIN", 3, numeric};
    case UMAX: return {"UMAX", 3, numeric};
    case FMIN: return {"FMIN", 3, numeric};
    case FMAX: return {"FMAX", 3, numeric};
    case FABS: return {"FABS", 2, numeric};
    case FTEST: return {"FTEST", 3, numeric};
    case FSQRT: return {"FSQRT", 2, squareRoot};
    case POPCNT: return {"POPCNT", 2, bitOps};
    case CLZ: return {"CLZ", 2, bitOps};
    case CTZ: return {"CTZ", 2, bitOps};
    case ROTL: return {"ROTL", 3, bitOps};
    case ROTR: return {"ROTR", 3, bitOps};
    case BFE: return {"BFE", 2, bitOps};
    case SBFE: return {"SBFE", 2, bitOps};
    case BFI: return {"BFI", 3, bitOps};
    case BSET: return {"BSET", 3, bitOps};
    case BCLR: return {"BCLR", 3, bitOps};
    case BTOG: return {"BTOG", 3, bitOps};
    case BTEST: return {"BTEST", 3, bitOps};
    case BLSR: return {"BLSR", 2, bitOps};
    case BLSI: return {"BLSI", 2, bitOps};
    case GETPC: return {"GETPC", 1};
    case JMPR: return {"JMPR", 1, 0, false};
    case CALLR: return {"CALLR", 2, 0, false};
    }
    throw std::invalid_argument("unknown VM opcode");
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
