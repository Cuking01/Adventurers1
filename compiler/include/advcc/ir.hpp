#pragma once

#include "vm.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

// Word-oriented SSA shared by source languages. Objects stay in explicitly
// addressed storage. Only single-cell values pass through the SSA graph.
namespace advcc::ir {

using adventure::vm::Index;
using adventure::vm::Op;
using adventure::vm::Word;
using Id = Index;
inline constexpr Id none = std::numeric_limits<Id>::max();

enum class Type { unit, i64, u64, f64, pointer, mask };

enum class Kind {
    parameter,    // index in the current block's parameters (entry = ABI arguments)
    constant,     // raw cell bits
    local,        // address of cell at index within the function's locals
    global,       // absolute VM address, starts at 1
    function,     // zero-based function index; becomes a one-based pointer
    compute,      // VM arithmetic/logic opcode, data holds the LOP3 table
    load,         // address
    store,        // address, value
    call,         // data is function index, inputs are arguments
    callIndirect, // inputs are function pointer, arguments
    system,       // data is host call index, inputs are arguments
};

struct Node {
    Kind kind;
    Type type;
    Word data = 0;
    std::vector<Id> inputs{};
    Op op = Op::NOP;
};

struct Edge {
    Id block = none;
    std::vector<Id> arguments{};
};

enum class End { missing, jump, branch, ret, trap };
struct Terminator {
    End kind = End::missing;
    Id value = none; // branch condition, optional result, or trap code
    Edge yes{}, no{};
};

struct Block {
    std::vector<Id> parameters; // parallel assignments at the incoming edge
    std::vector<Id> code;       // excludes parameters
    Terminator end;
};

struct Function {
    std::string name;
    Type result = Type::unit;
    Index locals = 0;           // contiguous cells, separate from parameters and return value
    std::vector<Index> scalars; // offsets of independent one-cell locals eligible for promotion
    std::vector<Node> nodes;
    std::vector<Block> blocks{1}; // block 0 is entered only by calls

    explicit Function(std::string name = {}, Type result = Type::unit)
        : name(std::move(name)), result(result) {}
    Id addBlock();
    Id parameter(Id block, Type type);
    Id emit(Id block, Node node);
    Id constant(Id block, Word bits, Type type = Type::i64);
    Id compute(Id block, Op op, Type type, std::vector<Id> inputs, Word extra = 0);
    void jump(Id block, Id to, std::vector<Id> arguments = {});
    void branch(Id block, Id condition, Edge yes, Edge no);
    void ret(Id block, Id result = none);
};

struct System {
    std::string name;
    std::vector<Type> arguments;
    Type result = Type::unit;
    // A stable query has no effects, cannot fail, reads no script memory
    // and returns the same value for the same inputs throughout an execution.
    bool stable = false;
};

struct Module {
    std::vector<Function> functions;
    std::vector<Word> globals;
    std::vector<System> systems;
    Id entry = 0;
};

// Throws std::invalid_argument for malformed IR. Only reachable blocks need
// termination and dominance. Nodes removed from all blocks are inert.
void verify(const Module& module);
std::string dump(const Module& module);

// Return cell (if any), then the arguments in declaration order, then locals.
// Callers reserve a disjoint scratch window for each outgoing call, reusable
// after its return. A callee may extend beyond the end of the caller's frame.
adventure::vm::Program lower(const Module& module, bool optimize = true);

} // namespace advcc::ir
