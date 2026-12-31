#include "advcc/analysis.hpp"

#include "global_bounds.hpp"
#include "opcodes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <map>
#include <queue>
#include <span>
#include <stdexcept>
#include <utility>

namespace advcc::ir {
namespace {
namespace vm = adventure::vm;
using vm::Operand;
using I = vm::Instruction;

Index checked(Word n) {
    if (n >= none) throw std::length_error("VM index space exhausted during lowering");
    return Index(n);
}

bool isCall(Kind k) {
    return k == Kind::call || k == Kind::callIndirect;
}

// A negated integer inequality swaps its inputs. Floating-point comparisons
// keep their input order and negate the result, including unordered pairs.
Op compareJump(Op op, bool positive) {
    switch (op) {
    case Op::EQ: return positive ? Op::JEQ : Op::JNE;
    case Op::NE: return positive ? Op::JNE : Op::JEQ;
    case Op::SLT: return positive ? Op::JSLT : Op::JSLE;
    case Op::ULT: return positive ? Op::JULT : Op::JULE;
    case Op::SLE: return positive ? Op::JSLE : Op::JSLT;
    case Op::ULE: return positive ? Op::JULE : Op::JULT;
    case Op::FEQ: return positive ? Op::JFEQ : Op::JFNE;
    case Op::FLT: return positive ? Op::JFLT : Op::JFNLT;
    case Op::FLE: return positive ? Op::JFLE : Op::JFNLE;
    default: return Op::NOP;
    }
}

// The reserved prefix (ABI cells and addressable objects) cannot be recycled.
// The middle holds transient values. The suffix is shared by successive calls,
// parallel copy cycles, and instructions dereferencing a pointer literal.
struct Frame {
    std::vector<Operand> value;
    std::vector<std::uint8_t> uses; // saturated at three, for instruction selection
    std::vector<Index> offsets;
    Index objects;
    Index scratch;
    Index slots;
    bool hasCalls = false; // Skip argument lookahead in leaf functions.

    Frame(const Function& fn, const CFG& cfg, Lowering mode)
        : value(fn.nodes.size()), uses(mode == Lowering::optimized ? fn.nodes.size() : 0),
          offsets(fn.locals ? fn.nodes.size() : 0, none),
          objects(checked((fn.result != Type::unit) + fn.blocks[0].parameters.size())),
          scratch(checked(Word(objects) + fn.locals)), slots(0) {
        allocate(fn, cfg, mode);
        if (mode == Lowering::optimized) coalesceEdges(fn, cfg);
        slots = scratch;
    }

    void reserve(Word count) { slots = std::max(slots, checked(scratch + count)); }
    Index local(Id id) const { return offsets.empty() ? none : offsets[id]; }

    struct Branch {
        std::size_t prefix;
        Id condition;
        bool compare;
    };

    // The branch only observes zero vs nonzero. Peel bitcasts and
    // integer negations, then fold a final comparison if possible.
    // Never cross other instructions or drop a value used elsewhere.
    Branch branch(const Function& fn, const Block& block) const {
        auto size = block.code.size();
        Id id = block.end.value;
        if (!uses.empty() && block.end.kind == End::branch) {
            while (size && block.code[size - 1] == id && uses[id] == 1) {
                const auto& n = fn.nodes[id];
                // A local address can be rematerialized by this MOV.
                // Its base need not have a physical slot at all.
                if (n.kind != Kind::compute || local(id) != none) break;
                if (compareJump(n.op, true) != Op::NOP) return {size - 1, id, true};
                if (n.op != Op::MOV && n.op != Op::NEG) break;
                id = n.inputs[0];
                --size;
            }
        }
        return {size, id, false};
    }

  private:
    using Position = std::size_t;

    // A producer followed only by single-use bitcasts can write straight
    // into the final destination. Keep casts until lowering to preserve
    // type information and the earlier cost model.
    Position producer(const Function& fn, const Block& block) const {
        Position i = block.code.size() - 1;
        while (i) {
            const auto& n = fn.nodes[block.code[i]];
            const auto prev = block.code[i - 1];
            if (n.kind != Kind::compute || n.op != Op::MOV || n.inputs[0] != prev ||
                uses[prev] != 1 || fn.nodes[prev].kind != Kind::compute)
                break;
            --i;
        }
        return i;
    }

    Position returnSuffix(const Function& fn, const Block& block) const {
        const Position end = block.code.size();
        if (uses.empty() || !end || block.end.kind != End::ret || block.end.value != block.code.back())
            return end;
        const auto kind = fn.nodes[block.code.back()].kind;
        if (kind == Kind::constant || kind == Kind::function || kind == Kind::global) return end;
        return producer(fn, block);
    }

    bool occupies(Id id, Index slot) const {
        return value[id].mode == vm::Mode::local && value[id].value == slot;
    }

    // The parameter slot is dead before the edge except for possible
    // reads by the parallel copy itself. Preserve those sources, even
    // for permutations. A repeated source also needs its original slot.
    Index edgeSlot(const Function& fn, const Edge& edge, Id id) const {
        if (uses[id] != 1 || value[id].mode != vm::Mode::local || local(id) != none) return none;
        const auto arg = std::ranges::find(edge.arguments, id);
        if (arg == edge.arguments.end()) return none;
        const Id param = fn.blocks[edge.block].parameters[arg - edge.arguments.begin()];
        const Index slot = Index(value[param].value);
        // The final bitcast may already use the desired slot, while its
        // producer still occupies a different one. Only sibling reads
        // need the old contents after that producer executes.
        for (Id other : edge.arguments)
            if (other != id && occupies(other, slot)) return none;
        return slot;
    }

    // Move a sole block parameter only if the following straight-line
    // code proves that its new slot cannot be clobbered or read early.
    Index joinSlot(const Function& fn, const CFG& cfg, Id b) const {
        const auto& block = fn.blocks[b];
        const auto& t = block.end;
        const Id param = block.parameters.front();
        if (t.kind == End::ret && block.code.empty() && t.value == param) return 0;
        if (uses[param] != 1) return none;

        // A loop latch can forward one value unchanged while computing
        // e.g. the next index. Only target an ordinary multi-parameter
        // header, so later join coalescing cannot relocate that slot.
        if (t.kind == End::jump && t.yes.arguments.size() > 1 && cfg.dominates(t.yes.block, b)) {
            const Index slot = edgeSlot(fn, t.yes, param);
            if (slot == none) return none;
            for (Id id : block.code) {
                if (value[id].mode == vm::Mode::immediate) continue;
                const auto& n = fn.nodes[id];
                if (n.kind != Kind::compute || occupies(id, slot)) return none;
                for (Id input : n.inputs)
                    if (occupies(input, slot)) return none;
            }
            return slot;
        }

        // A call result can stay in scratch through the edge if the
        // first instruction consumes it. Immediates emit no instructions.
        if (hasCalls) {
            for (Id id : block.code) {
                if (value[id].mode == vm::Mode::immediate) continue;
                const auto& n = fn.nodes[id];
                if (n.kind == Kind::compute && n.op != Op::MOV &&
                    std::ranges::find(n.inputs, param) != n.inputs.end())
                    return scratch;
                break;
            }
        }
        return none;
    }

    // Preserve already-free incoming copies, with one exception for loop
    // latches. Only reserve scratch when a call can write its result there.
    bool profitableJoin(const Function& fn, const CFG& cfg, Id b, Index slot) const {
        bool hasCall = false, movedCopy = false;
        const auto& end = fn.blocks[b].end;
        const Index previous = Index(value[fn.blocks[b].parameters.front()].value);
        for (Id pred : cfg.predecessors[b]) {
            const auto& from = fn.blocks[pred];
            for (const auto* edge : {&from.end.yes, &from.end.no}) {
                if (edge->block != b) continue;
                const Id id = edge->arguments.front();
                const auto& n = fn.nodes[id];
                // The final producer can itself target the parameter.
                // MOV may already be free due to source coalescing.
                if (from.end.kind == End::jump && !from.code.empty() && from.code.back() == id &&
                    uses[id] == 1 && local(id) == none && value[id].mode == vm::Mode::local &&
                    (n.kind != Kind::compute || n.op != Op::MOV)) {
                    hasCall |= isCall(n.kind);
                } else if (occupies(id, previous)) {
                    // The latch already copies this value into the header.
                    // Moving that copy to one unconditional predecessor
                    // keeps other paths (e.g. continue) free of both copies.
                    if (slot == scratch || end.kind != End::jump || from.end.kind != End::jump || movedCopy)
                        return false;
                    movedCopy = true;
                }
            }
        }
        return slot != scratch || hasCall;
    }

    void coalesceEdges(const Function& fn, const CFG& cfg) {
        for (Id b : cfg.order) {
            if (!b || fn.blocks[b].parameters.size() != 1) continue;
            const Index slot = joinSlot(fn, cfg, b);
            if (slot != none && profitableJoin(fn, cfg, b, slot))
                value[fn.blocks[b].parameters.front()] = vm::local(slot);
        }
        // RPO can keep a slot live through another arm of a branch.
        // Once all parameter slots are fixed, let the last producer on
        // an unconditional edge write its parameter directly.
        for (Id b : cfg.order) {
            const auto& from = fn.blocks[b];
            if (from.end.kind != End::jump || from.code.empty() || from.end.yes.arguments.empty()) continue;
            const Index slot = edgeSlot(fn, from.end.yes, from.code.back());
            if (slot == none) continue;
            // All other edge arguments still read their original slots.
            // Stop at a rematerialized frame address or a folded literal.
            const auto first = producer(fn, from);
            for (Position i = from.code.size(); i > first; --i) {
                const auto id = from.code[i - 1];
                if (local(id) != none || value[id].mode != vm::Mode::local) break;
                value[id] = vm::local(slot);
            }
        }
    }

    // Fold address arithmetic without moving an object or making any
    // no-alias assumption. The VM's ADD/SUB operate modulo 2^64. Only an
    // offset inside this frame's local objects permits direct addressing.
    Index offset(const Function& fn, const Node& n, bool optimize) const {
        if (n.kind == Kind::local) return Index(n.data);
        if (!optimize || n.kind != Kind::compute || n.type != Type::pointer) return none;
        Id base = n.inputs[0];
        if (n.op == Op::MOV) return local(base);
        if (n.op != Op::ADD && n.op != Op::SUB) return none;
        Id delta = n.inputs[1];
        if (n.op == Op::ADD && local(base) == none) std::swap(base, delta);
        if (local(base) == none || fn.nodes[delta].kind != Kind::constant) return none;
        Word amount = fn.nodes[delta].data;
        Word index = local(base) + (n.op == Op::ADD ? amount : -amount);
        return index < fn.locals ? Index(index) : none;
    }

    // Global addresses become numbers only after link-time relocation.
    // Materialize chains of constant pointer offsets as immediates. This
    // says nothing about whether dereferencing the result is valid.
    Operand addressLiteral(const Node& n) const {
        if (n.kind != Kind::compute || n.type != Type::pointer ||
            (n.op != Op::MOV && n.op != Op::ADD && n.op != Op::SUB))
            return {};
        const auto a = value[n.inputs[0]];
        if (a.mode != vm::Mode::immediate) return {};
        if (n.op == Op::MOV) return a;
        const auto b = value[n.inputs[1]];
        if (b.mode != vm::Mode::immediate) return {};
        return vm::imm(n.op == Op::ADD ? a.value + b.value : a.value - b.value);
    }

    void allocate(const Function& fn, const CFG& cfg, Lowering mode) {
        const bool optimize = mode == Lowering::optimized;
        std::vector<Position> last(fn.nodes.size()), end(fn.blocks.size());
        // A forward edge suggests using its argument's slot for the
        // parameter. On a backedge the parameter was allocated first, so
        // suggest the reverse. Prefer the loop-carried copy when both apply.
        struct Hint {
            Id back = none, forward = none;
        };
        std::vector<Hint> hints;
        Position position = 0;
        auto read = [&](Id id) {
            if (optimize && uses[id] < 3) ++uses[id];
            last[id] = position;
        };
        for (Id b : cfg.order) {
            const auto& block = fn.blocks[b];
            ++position; // simultaneous parameter definitions
            for (Id id : block.code) {
                const auto& n = fn.nodes[id];
                hasCalls |= isCall(n.kind);
                ++position; // read inputs before assigning the result
                if (!offsets.empty()) offsets[id] = offset(fn, n, optimize);
                if (local(id) != none) {
                    ++position;
                    continue; // an LEA needs no intermediate address
                }
                for (std::size_t i = 0; i < n.inputs.size(); ++i) {
                    const auto input = n.inputs[i];
                    if (i == 0 && (n.kind == Kind::load || n.kind == Kind::store) && local(input) != none)
                        continue; // direct frame access needs no address materialization
                    if (optimize && isCall(n.kind) && (i != 0 || n.kind != Kind::callIndirect) &&
                        local(input) != none)
                        continue; // directly materialized in the call's argument area
                    read(input);
                }
                ++position;
            }
            end[b] = ++position;
            if (block.end.value != none) read(block.end.value);
            for (const Edge* edge : {&block.end.yes, &block.end.no}) {
                for (std::size_t i = 0; i < edge->arguments.size(); ++i) {
                    Id input = edge->arguments[i];
                    read(input);
                    if (!optimize) continue;
                    if (hints.empty()) hints.resize(fn.nodes.size());
                    Id param = fn.blocks[edge->block].parameters[i];
                    if (cfg.position[b] < cfg.position[edge->block])
                        hints[param].forward = input;
                    else
                        hints[input].back = param;
                }
            }
        }

        using Interval = std::pair<Position, Index>;
        std::priority_queue<Interval, std::vector<Interval>, std::greater<>> active;
        std::vector<Index> free;
        const Index first = scratch;
        std::vector<Index> available(hints.size(), none);
        auto expire = [&] {
            while (!active.empty() && active.top().first < position) {
                const auto slot = active.top().second;
                if (!available.empty()) available[slot - first] = Index(free.size());
                free.push_back(slot);
                active.pop();
            }
        };
        auto availableSlot = [&](Id other) {
            if (other == none) return none;
            const auto source = value[other];
            if (source.mode != vm::Mode::local || source.value < first) return none;
            return available[source.value - first];
        };
        auto reuse = [&](Id id, Id next) {
            if (!hints.empty()) {
                Index i = availableSlot(hints[id].back);
                if (i == none) i = availableSlot(hints[id].forward);
                // The preferred slot may still be an input of the next
                // loop update. Leave its own destination free if possible
                // to avoid turning two updates into a parallel swap.
                if (i == none && next != none && hints[id].back != none && free.size() > 1 &&
                    availableSlot(hints[next].back) == free.size() - 1)
                    i = Index(free.size() - 2);
                if (i != none) {
                    std::swap(free[i], free.back());
                    available[free[i] - first] = i;
                }
                available[free.back() - first] = none;
            }
            Index slot = free.back();
            free.pop_back();
            return slot;
        };
        auto allocateValue = [&](Id id, Id next = none) {
            const auto& n = fn.nodes[id];
            if (n.type == Type::unit) return;
            // A discarded return value never leaves the call area.
            if (optimize && isCall(n.kind) && !last[id]) return;
            if (n.kind == Kind::constant || n.kind == Kind::global) {
                value[id] = vm::imm(n.kind == Kind::global ? n.data + vm::globalBase - 1 : n.data);
            } else if (n.kind == Kind::function) {
                value[id] = vm::imm(n.data + 1);
            } else if (auto ptr = optimize ? addressLiteral(n) : Operand{}; ptr.mode == vm::Mode::immediate) {
                value[id] = ptr;
            } else if (local(id) == none || last[id]) {
                Index slot;
                if (free.empty()) {
                    slot = scratch;
                    scratch = checked(Word(scratch) + 1);
                } else
                    slot = reuse(id, next);
                value[id] = vm::local(slot);
                // Only SSA values enter this pool. The ABI prefix and every
                // addressable object retain fixed storage even at -O0.
                if (mode != Lowering::reference) active.emplace(std::max(position, last[id]), slot);
            }
        };

        // In reverse postorder a definition precedes all its uses. Crossing a
        // backwards edge can keep a value alive after its last textual use.
        // Conservatively extend everything live on entry to the target through
        // the latest such predecessor, before allocating any block parameters.
        position = 0;
        for (Id b : cfg.order) {
            const auto& block = fn.blocks[b];
            ++position;
            expire();
            Position through = 0;
            for (Id pred : cfg.predecessors[b])
                through = std::max(through, end[pred]);
            while (!active.empty() && active.top().first < through) {
                const auto slot = active.top().second;
                active.pop();
                active.emplace(through, slot);
            }
            // With one forward edge and one backedge, reserve incoming
            // slots before a parameter like a constant trip count claims
            // one. At joins of multiple forward edges this can instead
            // create a costly permutation on another path.
            if (optimize && through > position && cfg.predecessors[b].size() == 2 &&
                block.parameters.size() > 1) {
                for (Id id : block.parameters)
                    if (availableSlot(hints[id].forward) != none) allocateValue(id);
            }
            for (Id id : block.parameters) {
                if (!b)
                    value[id] = vm::local((fn.result != Type::unit) + fn.nodes[id].data);
                else if (value[id].mode == vm::Mode::unused)
                    allocateValue(id);
            }
            const auto result = returnSuffix(fn, block);
            const auto prefix = branch(fn, block).prefix;
            for (Position i = 0; i < block.code.size(); ++i) {
                const Id id = block.code[i];
                position += 2;
                expire();
                if (i >= prefix) continue;
                if (i >= result)
                    value[id] = vm::local(0);
                else
                    allocateValue(id, i + 1 < block.code.size() ? block.code[i + 1] : none);
            }
            ++position;
        }
    }
};

class Emitter {
    const Function& fn;
    vm::Program& p;
    bool optimize;
    CFG cfg;
    Frame frame;

    std::vector<Index> labels;
    std::vector<std::pair<Index, Id>> fixups;

    Index pc() const { return checked(p.code.size()); }
    void emit(I ins) {
        if (p.code.size() >= none - 1) throw std::length_error("too many VM instructions");
        p.code.push_back(ins);
    }

    void move(Operand to, Operand from) {
        if (to.mode != from.mode || to.value != from.value) emit({Op::MOV, to, from});
    }

    bool absoluteCell(Id id) const {
        if (!optimize) return fn.nodes[id].kind == Kind::global;
        const auto ptr = frame.value[id];
        return ptr.mode == vm::Mode::immediate && ptr.value && ptr.value < vm::globalBase + p.globals.size();
    }

    Operand dereference(Id id) {
        if (frame.local(id) != none) return vm::local(frame.objects + frame.local(id));
        const auto pointer = frame.value[id];
        if (absoluteCell(id)) return vm::absolute(pointer.value);
        if (pointer.mode == vm::Mode::local) return vm::indirect(pointer.value);
        if (pointer.mode == vm::Mode::absolute) return vm::indirectAbsolute(pointer.value);
        // Even a constant address may be invalid or depend on VM options. Keep
        // the run-time check rather than rejecting the whole image at load time.
        frame.reserve(1);
        move(vm::local(frame.scratch), pointer);
        return vm::indirect(frame.scratch);
    }

    void call(const Node& node, Operand dest) {
        const bool returns = node.type != Type::unit;
        const auto args = std::span(node.inputs).subspan(node.kind == Kind::callIndirect ? 1 : 0);
        const Index base = frame.scratch;
        frame.reserve(returns + args.size());
        for (std::size_t i = 0; i < args.size(); ++i) {
            const auto arg = vm::local(Word(base) + returns + i);
            if (optimize && frame.local(args[i]) != none)
                emit({Op::LEA, arg, dereference(args[i])});
            else
                move(arg, frame.value[args[i]]);
        }
        if (node.kind == Kind::callIndirect)
            emit(I::callIndirect(frame.value[node.inputs[0]], base));
        else
            emit(I::call(checked(node.data), base));
        if (returns && dest.mode != vm::Mode::unused) move(dest, vm::local(base));
    }

    void instruction(Id id, Operand dest) {
        const auto& n = fn.nodes[id];
        switch (n.kind) {
        case Kind::parameter:
        case Kind::constant:
        case Kind::global:
        case Kind::function:
            break;
        case Kind::local:
        case Kind::compute: {
            if (frame.local(id) != none) {
                if (dest.mode != vm::Mode::unused) emit({Op::LEA, dest, dereference(id)});
                break;
            }
            Operand operands[3]{};
            for (std::size_t i = 0; i < n.inputs.size(); ++i)
                operands[i] = frame.value[n.inputs[i]];
            if (n.op == Op::MOV)
                move(dest, operands[0]);
            else
                emit({n.op, dest, operands[0], operands[1], operands[2], Index(n.data)});
            break;
        }
        case Kind::load:
            move(dest, dereference(n.inputs[0]));
            break;
        case Kind::store:
            move(dereference(n.inputs[0]), frame.value[n.inputs[1]]);
            break;
        case Kind::system:
            emit(I::sys(dest, frame.value[n.inputs[0]], frame.value[n.inputs[1]], frame.value[n.inputs[2]]));
            break;
        case Kind::call:
        case Kind::callIndirect:
            call(n, dest);
            break;
        }
    }

    bool fixedCell(Id address) const { return frame.local(address) != none || absoluteCell(address); }

    bool indirectCell(Id address) const {
        const auto mode = frame.value[address].mode;
        return !fixedCell(address) && (mode == vm::Mode::local || mode == vm::Mode::absolute);
    }

    // Read a fixed object cell or a call result in place until its last
    // use. Neither can alias a recycled temporary. Both are invalidated
    // by writes and calls. The call result occupies the scratch slot,
    // also reused by pointer literals and outgoing arguments.
    bool shortUse(const Block& block, std::size_t pos, Id id) const {
        auto remaining = frame.uses[id];
        if (!remaining || remaining > 2) return false;
        const auto& source = fn.nodes[id];
        const bool call = isCall(source.kind);
        if (!call && !fixedCell(source.inputs[0])) return false;
        for (unsigned steps = 0; steps < 8; ++steps, ++pos) {
            if (pos == block.code.size()) {
                const auto& t = block.end;
                return remaining == 1 && t.value == id && (t.kind == End::branch || t.kind == End::ret);
            }
            const auto& n = fn.nodes[block.code[pos]];
            if (call && isCall(n.kind)) return false;
            if (call && (n.kind == Kind::load || n.kind == Kind::store)) {
                const auto ptr = n.inputs[0];
                if (!fixedCell(ptr) && !indirectCell(ptr)) return false;
            }
            for (Id input : n.inputs)
                if (input == id && --remaining == 0) return true;
            if (n.kind == Kind::store || n.kind == Kind::system || isCall(n.kind)) return false;
        }
        return false;
    }

    // A single VM computation can consume up to three consecutive indirect loads.
    // Each must be used exactly once, by this computation, in read order.
    // Then every suffix also folds, so no temporary write can invalidate
    // an earlier address. A pointer literal would require such a write.
    // Let shortUse handle fixed cells separately.
    bool groupedLoads(const Block& block, std::size_t pos, Id id) const {
        if (!indirectCell(fn.nodes[id].inputs[0])) return false;
        Id pending[3]{id};
        std::size_t count = 1;
        for (unsigned step = 0; step < 8 && pos < block.code.size(); ++step, ++pos) {
            const Id next = block.code[pos];
            const auto& n = fn.nodes[next];
            if (frame.value[next].mode == vm::Mode::immediate) continue;
            // A fixed cell already read in place needs no temporary,
            // even if it holds the address of the next dynamic read.
            if (n.kind == Kind::load && fixedCell(n.inputs[0]) && shortUse(block, pos + 1, next)) continue;
            if (n.kind == Kind::load && count < 3 && frame.uses[next] == 1 && indirectCell(n.inputs[0])) {
                pending[count++] = next;
                continue;
            }
            if (n.kind != Kind::compute) return false;
            std::size_t i = 0;
            for (Id input : n.inputs)
                if (input == pending[i] && ++i == count) return true;
            return false;
        }
        return false;
    }

    // At each loop entry the mask has at most count significant bits
    // left, less one per increment of index. Only a nonempty mask can
    // reach the callback, so index is always less than count.
    bool maskBounds(Id h, Id mask, Id index, Word count) const {
        const auto& params = fn.blocks[h].parameters;
        auto parameter = [&](Id id) {
            auto i = fn.nodes[id].data;
            return i < params.size() && params[i] == id;
        };
        if (!parameter(mask) || !parameter(index) || cfg.predecessors[h].size() != 2) return false;
        auto step = [&](const Node& n, Op op, Id prior) {
            if (n.kind != Kind::compute || n.op != op || n.inputs[0] != prior) return false;
            const auto& amount = fn.nodes[n.inputs[1]];
            return amount.kind == Kind::constant && amount.data == 1;
        };
        for (Id p : cfg.predecessors[h]) {
            const auto& edge = fn.blocks[p].end;
            if (edge.kind != End::jump) return false;
            const auto& i = fn.nodes[edge.yes.arguments[fn.nodes[index].data]];
            const auto& bits = fn.nodes[edge.yes.arguments[fn.nodes[mask].data]];
            if (i.kind == Kind::constant && !i.data) {
                if (count >= 64) continue;
                if (bits.kind != Kind::compute || bits.op != Op::AND) return false;
                const auto& limit = fn.nodes[bits.inputs[1]];
                if (limit.kind != Kind::constant || Word(std::bit_width(limit.data)) > count) return false;
            } else if (!step(i, Op::ADD, index) || !step(bits, Op::SHR, mask)) {
                return false;
            }
        }
        return true;
    }

    // Delaying a callback-table load until CALLR crosses the stores
    // staging its arguments. Prove the source is inside the globals, not
    // in that scratch area. Nothing here assumes the table is immutable.
    bool tableCell(Id b, Id pointer) const {
        if (frame.value[pointer].mode != vm::Mode::local) return false;
        const auto range = detail::globalIndex(fn, pointer, p.globals.size());
        if (!range) return false;
        if (range->bounded(fn)) return true;
        const auto [index, count] = *range;
        // Accept a short dominating unsigned guard only if this child
        // is reachable exclusively via its true edge. A join between
        // the two edges (including the same destination) proves nothing.
        for (int n = 0; b && n < 4; ++n, b = cfg.idom[b]) {
            if (cfg.predecessors[b].size() != 1) continue;
            const auto& test = fn.blocks[cfg.idom[b]].end;
            if (test.kind != End::branch || test.yes.block != b) continue;
            const auto& cmp = fn.nodes[test.value];
            if (cmp.kind == Kind::parameter && maskBounds(cfg.idom[b], test.value, index, count)) return true;
            if (cmp.kind != Kind::compute || cmp.op != Op::ULT || cmp.inputs[0] != index) continue;
            const auto& bound = fn.nodes[cmp.inputs[1]];
            if (bound.kind == Kind::constant && bound.data <= count) return true;
        }
        return false;
    }

    bool consumeLoad(Id b, std::size_t pos, Id id, const Node* next) const {
        const auto& block = fn.blocks[b];
        if (shortUse(block, pos, id)) return true;
        if (frame.uses[id] != 1) return false;
        if (!next) return block.end.kind == End::branch && block.end.value == id;
        if (next->kind == Kind::load) return groupedLoads(block, pos, id);
        if (next->kind == Kind::callIndirect && next->inputs[0] == id)
            return tableCell(b, fn.nodes[id].inputs[0]);
        return next->kind == Kind::compute && std::ranges::find(next->inputs, id) != next->inputs.end();
    }

    // MOV checks its destination first. Combine *dst = *src only if
    // at most one address can fault. A dominating access to either SSA
    // value suffices: the VM address range cannot shrink during a call.
    // Search before this load, since a self-copy can disappear entirely.
    bool checkedCopy(Id b, std::size_t pos, Id src, Id dst) const {
        if (!indirectCell(src) || !indirectCell(dst)) return false;
        for (int depth = 0; depth < 4; ++depth) {
            const auto& code = fn.blocks[b].code;
            for (int i = 0; pos && i < 8; ++i) {
                const auto& n = fn.nodes[code[--pos]];
                if ((n.kind == Kind::load || n.kind == Kind::store) &&
                    (n.inputs[0] == src || n.inputs[0] == dst))
                    return true;
            }
            if (!b) break;
            b = cfg.idom[b];
            pos = fn.blocks[b].code.size();
        }
        return false;
    }

    // The VM checks destinations before reading sources. A read-modify-write
    // can target a dynamic address if that very address has already been
    // read or is the first dynamic read in this instruction. A total
    // operation with only direct operands cannot fault before the store.
    // A self MOV would vanish and lose its address check.
    bool checkedStore(const Node& n, Id address) const {
        if (fixedCell(address)) return true;
        if (n.kind != Kind::compute || n.op == Op::MOV || !indirectCell(address)) return false;
        for (Id input : n.inputs) {
            const auto& source = fn.nodes[input];
            if (source.kind == Kind::load && source.inputs[0] == address) return true;
            const auto mode = frame.value[input].mode;
            if (mode == vm::Mode::indirect || mode == vm::Mode::indirectAbsolute) return false;
        }
        return !mayFault(n.op);
    }

    // A[i] = f(x) often computes f(x) just before the address. Both
    // computations must be total and the address slot cannot clobber
    // an input still needed by f. Only cross this one instruction.
    bool reorderStore(const Node& n, Id address) const {
        const auto& pointer = fn.nodes[address];
        if (pointer.kind != Kind::compute || n.kind != Kind::compute || fixedCell(address) ||
            mayFault(pointer.op) || mayFault(n.op) || !checkedStore(n, address))
            return false;
        auto conflicts = [&](Id id) {
            const auto operand = frame.value[id];
            return operand.mode == vm::Mode::local && operand.value == frame.value[address].value;
        };
        return std::ranges::none_of(n.inputs, conflicts);
    }

    // The next call owns the outgoing argument area. A value with a
    // single use can be produced there while evaluating the remaining
    // arguments. Cross only total computations and loads disjoint from
    // that area. The first outgoing slot may still hold a previous result.
    Index argumentSlot(Id b, std::size_t pos, Id id) const {
        const auto& code = fn.blocks[b].code;
        for (unsigned step = 0; step < 6 && pos < code.size(); ++step, ++pos) {
            const auto& n = fn.nodes[code[pos]];
            if (isCall(n.kind)) {
                // CALLR's target is not an argument.
                const auto args = std::span(n.inputs).subspan(n.kind == Kind::callIndirect);
                const auto arg = std::ranges::find(args, id);
                if (arg == args.end()) break;
                const auto offset = (n.type != Type::unit) + std::size_t(arg - args.begin());
                if (step && !offset) break;
                return checked(Word(frame.scratch) + offset);
            }
            if (frame.value[code[pos]].mode == vm::Mode::immediate) continue;
            if (n.kind == Kind::compute && !mayFault(n.op)) {
                if (std::ranges::find(n.inputs, id) != n.inputs.end()) break;
                continue;
            }
            if (n.kind == Kind::load && (fixedCell(n.inputs[0]) || tableCell(b, n.inputs[0]))) continue;
            break;
        }
        return none;
    }

    // Combine identical literal stores. Direct cells are always valid.
    // For a variable pointer we must also preserve earlier writes when
    // a later address faults, even when a 64-bit offset wraps to zero.
    bool fill(const Block& block, std::size_t prefix, std::size_t& first) {
        using vm::Mode;
        const auto& initial = fn.nodes[block.code[first]];
        const Operand value = frame.value[initial.inputs[1]];
        if (value.mode != Mode::immediate) return false;
        const Id base = initial.inputs[0];
        const bool fixed = fixedCell(base);
        if (!fixed && frame.value[base].mode != Mode::local) return false;
        auto dest = dereference(base);
        auto skip = [&](std::size_t cursor) {
            while (cursor < prefix) {
                const Id id = block.code[cursor];
                const auto mode = frame.value[id].mode;
                if (mode != Mode::immediate && !(mode == Mode::unused && frame.local(id) != none)) break;
                ++cursor;
            }
            return cursor;
        };
        std::size_t last = first;
        Index width = 1, required = 0;
        while (width < vm::maxFill) {
            auto cursor = skip(last + 1);
            if (cursor == prefix) break;
            const Id step = block.code[cursor];
            if (!fixed) {
                // Match offsets 0, N-1, N-2, ..., 1. The first store
                // proves the low end; the second checks the high end.
                const auto& add = fn.nodes[step];
                if (add.kind != Kind::compute || add.type != Type::pointer || add.op != Op::ADD ||
                    frame.local(step) != none || frame.uses[step] != 1)
                    break;
                Id origin = add.inputs[0], delta = add.inputs[1];
                if (origin != base) std::swap(origin, delta);
                const auto& offset = fn.nodes[delta];
                if (origin != base || offset.kind != Kind::constant || !offset.data ||
                    offset.data >= vm::maxFill)
                    break;
                if (width == 1) required = Index(offset.data + 1);
                if (offset.data != required - width) break;
                cursor = skip(cursor + 1);
                if (cursor == prefix) break;
            }
            const auto& store = fn.nodes[block.code[cursor]];
            if (store.kind != Kind::store) break;
            const auto next = frame.value[store.inputs[1]];
            if (next.mode != Mode::immediate || next.value != value.value) break;
            const Id ptr = store.inputs[0];
            if (fixed) {
                if (!fixedCell(ptr)) break;
                const auto cell = dereference(ptr);
                if (cell.mode != dest.mode) break;
                if (cell.value + 1 == dest.value)
                    dest.value = cell.value;
                else if (cell.value != dest.value + width)
                    break;
            } else if (ptr != step)
                break;
            last = cursor;
            if (++width == required) break;
        }
        if (width == 1 || (!fixed && width != required)) return false;
        // Keep the original first write. A failed FILL then leaves
        // exactly that cell modified.
        if (!fixed) move(dest, value);
        emit({Op::FILL, dest, value, {}, {}, width});
        first = last;
        return true;
    }

    // The address was just emitted into a private, single-use temporary.
    // Fold only the memory transfer that remains after load forwarding
    // and bulk stores. A second dynamic destination could fault before
    // evaluating the address inputs, so keep that case separate.
    bool indexedTransfer(Id address, const Node& n, Operand dest) {
        if ((n.kind != Kind::store && n.kind != Kind::load) || n.inputs[0] != address) return false;
        if (n.kind == Kind::load && dest.mode != vm::Mode::local && dest.mode != vm::Mode::absolute)
            return false;
        auto& sum = p.code.back();
        if (sum.op != fn.nodes[address].op || sum.mode(0) != vm::Mode::local ||
            sum.value[0] != frame.value[address].value)
            return false;
        const Operand x{sum.mode(1), sum.value[1]}, y{sum.mode(2), sum.value[2]};
        const auto z = sum.op == Op::ADD ? vm::imm(0) : Operand{sum.mode(3), sum.value[3]};
        if (n.kind == Kind::load)
            sum = {Op::LDX, dest, x, y, z};
        else
            sum = {Op::STX, x, y, z, frame.value[n.inputs[1]]};
        return true;
    }

    void instructions(Id b) {
        const auto& block = fn.blocks[b];
        const auto prefix = frame.branch(fn, block).prefix;
        Id pending = none;
        for (std::size_t i = 0; i < prefix; ++i) {
            const Id id = block.code[i];
            auto dest = frame.value[id];
            if (dest.mode == vm::Mode::immediate) continue;
            const Id previous = std::exchange(pending, none);
            const auto& n = fn.nodes[id];
            if (optimize && n.kind == Kind::store && fill(block, prefix, i)) continue;
            const auto uses = optimize ? frame.uses[id] : 0;
            if (dest.mode == vm::Mode::local &&
                (uses == 1 || (uses == 2 && (n.kind == Kind::load || isCall(n.kind))))) {
                // Immediates have no emitted instruction and occupy no slot.
                std::size_t j = i + 1;
                while (j < block.code.size() && frame.value[block.code[j]].mode == vm::Mode::immediate)
                    ++j;
                const Node* next = j < block.code.size() ? &fn.nodes[block.code[j]] : nullptr;
                if (isCall(n.kind) && shortUse(block, j, id))
                    dest = frame.value[id] = vm::local(frame.scratch);
                // The VM reads every source before writing the result. No
                // intervening operation may change the address or its contents.
                if (n.kind == Kind::load && consumeLoad(b, j, id, next)) {
                    frame.value[id] = dereference(n.inputs[0]);
                    continue;
                }
                // A raw type change often precedes its only consumer. A
                // register source stays intact through this next operation's
                // reads. Exclude indirect operands, scratch and rematerialized
                // addresses, whose lifetimes or faults can depend on lowering.
                if (n.kind == Kind::compute && n.op == Op::MOV && frame.local(id) == none && next &&
                    next->kind == Kind::compute &&
                    std::ranges::find(next->inputs, id) != next->inputs.end()) {
                    const auto source = frame.value[n.inputs[0]];
                    if (source.mode == vm::Mode::local && source.value < frame.scratch) {
                        frame.value[id] = source;
                        continue;
                    }
                }
                if (uses == 1 && next && next->type == Type::pointer && j + 1 < block.code.size() &&
                    frame.local(id) == none) {
                    const auto& store = fn.nodes[block.code[j + 1]];
                    const Id address = block.code[j];
                    if (store.kind == Kind::store && store.inputs[1] == id && store.inputs[0] == address &&
                        reorderStore(n, address)) {
                        instruction(address, frame.value[address]);
                        instruction(id, dereference(address));
                        i = j + 1;
                        continue;
                    }
                }
                if (uses == 1 && next && next->kind == Kind::store && next->inputs[1] == id) {
                    const Id address = next->inputs[0];
                    if (checkedStore(n, address) ||
                        (n.kind == Kind::load && checkedCopy(b, i, n.inputs[0], address))) {
                        dest = dereference(address);
                        i = j;
                    }
                }
                // Local addresses rematerialized by call() do not count
                // as uses. Their sole ordinary use might be much later.
                if (frame.hasCalls && uses == 1 && frame.local(id) == none && next) {
                    if (auto slot = argumentSlot(b, j, id); slot != none)
                        dest = frame.value[id] = vm::local(slot);
                }
            }
            if (previous != none && indexedTransfer(previous, n, dest)) continue;
            if (uses == 1 && n.kind == Kind::compute && n.type == Type::pointer &&
                (n.op == Op::ADD || n.op == Op::IADD3) && frame.local(id) == none &&
                dest.mode == vm::Mode::local)
                pending = id;
            instruction(id, dest);
        }
    }

    // Edge arguments are simultaneous assignments. Emit an assignment only
    // after all reads of its destination have completed. If all remaining
    // destinations are needed, only cycles remain. Save one source to break
    // a cycle; finish it before reusing the scratch cell.
    void copies(const Edge& edge) {
        if (edge.arguments.empty()) return;
        const auto& params = fn.blocks[edge.block].parameters;
        if (params.size() == 1) {
            move(frame.value[params[0]], frame.value[edge.arguments[0]]);
            return;
        }
        struct Copy {
            Operand source;
            std::size_t readers = 0;
        };
        std::map<Index, Copy> pending;
        for (std::size_t i = 0; i < edge.arguments.size(); ++i) {
            const auto dest = Index(frame.value[params[i]].value);
            const auto source = frame.value[edge.arguments[i]];
            if (source.mode != vm::Mode::local || source.value != dest) pending.emplace(dest, Copy{source});
        }
        auto sourceCopy = [&](Operand src) {
            return src.mode == vm::Mode::local ? pending.find(Index(src.value)) : pending.end();
        };
        for (const auto& [_, copy] : pending)
            if (auto it = sourceCopy(copy.source); it != pending.end()) ++it->second.readers;
        std::vector<Index> ready;
        for (const auto& [dest, copy] : pending)
            if (!copy.readers) ready.push_back(dest);
        while (!pending.empty()) {
            if (ready.empty()) {
                frame.reserve(1);
                auto& source = pending.begin()->second.source;
                move(vm::local(frame.scratch), source);
                ready.push_back(Index(source.value));
                source = vm::local(frame.scratch);
            }
            const Index dest = ready.back();
            ready.pop_back();
            auto it = pending.find(dest);
            const auto source = it->second.source;
            move(vm::local(dest), source);
            pending.erase(it);
            if (auto from = sourceCopy(source); from != pending.end() && --from->second.readers == 0)
                ready.push_back(from->first);
        }
    }

    // On this edge the first loop condition can be known even if the
    // latch still needs the comparison. Use the incoming arguments, not
    // the current contents of their destination slots. A computed test
    // must be the sole instruction and have no other use.
    bool knownEntry(const Edge& edge, bool enterOnTrue) const {
        const auto& header = fn.blocks[edge.block];
        const auto condition = header.end.value;
        const auto& test = fn.nodes[condition];
        bool computed = false;
        for (Id id : header.code) {
            const auto kind = fn.nodes[id].kind;
            if (kind == Kind::constant || kind == Kind::global || kind == Kind::function) continue;
            if (id != condition || kind != Kind::compute || frame.uses[id] != 1 || mayFault(test.op))
                return false;
            computed = true;
        }
        auto incoming = [&](Id id) {
            const auto& n = fn.nodes[id];
            if (n.kind == Kind::parameter && n.data < header.parameters.size() &&
                header.parameters[n.data] == id)
                id = edge.arguments[n.data];
            return id;
        };
        if (!computed) {
            const auto& value = fn.nodes[incoming(condition)];
            return value.kind == Kind::constant && (value.data != 0) == enterOnTrue;
        }
        // Strength reduction can turn i < count into p != base + size.
        // For the initial p == base this holds even on unsigned wrap.
        if (test.op == Op::NE && enterOnTrue) {
            const auto& bound = fn.nodes[incoming(test.inputs[1])];
            if (bound.kind == Kind::compute && bound.op == Op::ADD &&
                bound.inputs[0] == incoming(test.inputs[0])) {
                const auto& delta = fn.nodes[bound.inputs[1]];
                if (delta.kind == Kind::constant) return delta.data != 0;
            }
        }
        Word v[3]{};
        for (std::size_t i = 0; i < test.inputs.size(); ++i) {
            const auto& arg = fn.nodes[incoming(test.inputs[i])];
            if (arg.kind != Kind::constant) return false;
            v[i] = arg.data;
        }
        const auto result = vm::evaluate(test.op, v[0], v[1], v[2], Index(test.data));
        return result && (*result != 0) == enterOnTrue;
    }

    bool bareReturn(Id id) const {
        const auto& target = fn.blocks[id];
        const auto result = target.end.value;
        return target.code.empty() && target.end.kind == End::ret &&
               (result == none ||
                (frame.value[result].mode == vm::Mode::local && !frame.value[result].value));
    }

    void jump(const Edge& edge, Id next) {
        copies(edge);
        if (edge.block != next) {
            const auto& header = fn.blocks[edge.block];
            const auto& test = header.end;
            // Edge copies already established the return slot.
            if (optimize && bareReturn(edge.block)) {
                emit(Op::RET);
                return;
            }
            // Only omit a known first test when its body is next.
            // Bound header scans to the two edges of a regular loop.
            if (optimize && next != none && test.kind == End::branch &&
                cfg.predecessors[edge.block].size() == 2 &&
                (test.yes.block == next || test.no.block == next)) {
                const bool yes = test.yes.block == next;
                if (!needsCopies(yes ? test.yes : test.no) && knownEntry(edge, yes)) return;
            }
            fixups.emplace_back(pc(), edge.block);
            emit(I::jump(0));
        }
    }

    bool needsCopies(const Edge& edge) const {
        if (edge.arguments.empty()) return false;
        if (!optimize) return true;
        const auto& params = fn.blocks[edge.block].parameters;
        for (std::size_t i = 0; i < edge.arguments.size(); ++i) {
            const auto source = frame.value[edge.arguments[i]];
            if (source.mode != vm::Mode::local || source.value != frame.value[params[i]].value) return true;
        }
        return false;
    }

    void emitBranch(const Block& block, bool positive) {
        const auto test = frame.branch(fn, block);
        const auto id = test.condition;
        if (!test.compare) {
            emit(I::branch(positive ? Op::JNZ : Op::JZ, frame.value[id], 0));
            return;
        }
        const auto& n = fn.nodes[id];
        auto x = frame.value[n.inputs[0]], y = frame.value[n.inputs[1]];
        const auto op = compareJump(n.op, positive);
        if (op == Op::JEQ || op == Op::JNE) {
            if (x.mode == vm::Mode::immediate && !x.value) std::swap(x, y);
            if (y.mode == vm::Mode::immediate && !y.value) {
                emit(I::branch(op == Op::JEQ ? Op::JZ : Op::JNZ, x, 0));
                return;
            }
        } else if (!positive && vm::signature(op).feature == vm::compareBranch) {
            std::swap(x, y);
        }
        emit(I::branch(op, x, y, 0));
    }

    void branch(const Block& block, Id next) {
        const auto& t = block.end;
        // Prefer a fallthrough. Copies must execute only on their own edge,
        // after the condition has been read (it may share a parameter slot).
        bool fallYes = optimize && t.yes.block == t.no.block
                           ? !needsCopies(t.no)
                           : t.yes.block == next || (t.no.block != next && !needsCopies(t.no));
        // A shared exit may be physically distant. Emit its RET directly
        // after a backward branch instead of a jump on every iteration.
        if (optimize && fallYes && t.yes.block != next && t.yes.block != t.no.block &&
            labels[t.yes.block] != none && !needsCopies(t.yes) && bareReturn(t.no.block))
            fallYes = false;
        const Edge& fall = fallYes ? t.yes : t.no;
        const Edge& taken = fallYes ? t.no : t.yes;
        const auto at = pc();
        if (!needsCopies(taken)) {
            fixups.emplace_back(at, taken.block);
            emitBranch(block, !fallYes);
        } else {
            emitBranch(block, fallYes);
            jump(taken, none);
            p.code[at].extra = pc();
        }
        jump(fall, next);
    }

    // A rotated loop often begins with "jump to test" where the
    // conditional branch jumps back to the very next instruction.
    // Invert that branch in place of the jump. Work on actual VM code
    // so indirect reads, address checks and edge copies are preserved.
    void shortcut(Index at) {
        auto& jump = p.code[at];
        if (jump.op != Op::JMP) return;
        const auto& test = p.code[jump.extra];
        if (test.extra != at + 1) return;
        const Index exit = jump.extra + 1;
        const Operand x{test.mode(0), test.value[0]}, y{test.mode(1), test.value[1]};
        using enum Op;
        switch (test.op) {
        case JZ:
            jump = I::branch(JNZ, x, exit);
            break;
        case JNZ:
            jump = I::branch(JZ, x, exit);
            break;
        case JEQ:
            jump = I::branch(JNE, x, y, exit);
            break;
        case JNE:
            jump = I::branch(JEQ, x, y, exit);
            break;
        case JSLT:
            jump = I::branch(JSLE, y, x, exit);
            break;
        case JSLE:
            jump = I::branch(JSLT, y, x, exit);
            break;
        case JULT:
            jump = I::branch(JULE, y, x, exit);
            break;
        case JULE:
            jump = I::branch(JULT, y, x, exit);
            break;
        case JFEQ:
        case JFNE:
            jump = I::branch(compareJump(FEQ, test.op == JFNE), x, y, exit);
            break;
        case JFLT:
        case JFNLT:
            jump = I::branch(compareJump(FLT, test.op == JFNLT), x, y, exit);
            break;
        case JFLE:
        case JFNLE:
            jump = I::branch(compareJump(FLE, test.op == JFNLE), x, y, exit);
            break;
        default:
            break;
        }
    }

    // Put a short loop body immediately before its header.
    // The initial entry jumps to the test, subsequent iterations fall
    // through from the latch. Keep the exit adjacent to the test. Slot
    // allocation still uses the original RPO, only physical PCs change.
    std::span<const Id> loopBody(Id b, std::span<Id> selected) const {
        const auto& t = fn.blocks[b].end;
        const auto& preds = cfg.predecessors[b];
        if (t.kind != End::branch || preds.size() != 2 || t.yes.block == t.no.block) return {};
        const Id latch = cfg.position[preds[0]] > cfg.position[preds[1]] ? preds[0] : preds[1];
        if (fn.blocks[latch].end.kind != End::jump || !cfg.dominates(b, latch)) return {};

        const bool enterOnTrue = cfg.dominates(t.yes.block, latch);
        const auto& body = enterOnTrue ? t.yes : t.no;
        const auto& exit = enterOnTrue ? t.no : t.yes;
        const Id head = cfg.position[b], first = cfg.position[body.block], last = cfg.position[latch];
        const Id after = cfg.position[exit.block];
        if (head >= first || first > last || last - first >= selected.size()) return {};
        const bool split = first < after && after < last;
        if (after != head + 1) {
            if (first != head + 1) return {};
            if (!split && after != last + 1) {
                // An out-of-line return can replace the old latch jump.
                // Don't introduce a new jump from a fallthrough predecessor.
                const Id pre = preds[0] == latch ? preds[1] : preds[0];
                if (cfg.position[pre] + 1 == head || !bareReturn(exit.block) || needsCopies(exit)) return {};
            }
        }
        if (cfg.predecessors[body.block].size() != 1 || needsCopies(body)) return {};
        if (split) {
            // The jump to the first test can be inverted in place only
            // when that test is a single conditional instruction.
            const auto& header = fn.blocks[b];
            const auto prefix = frame.branch(fn, header).prefix;
            for (std::size_t i = 0; i < prefix; ++i)
                if (frame.value[header.code[i]].mode != vm::Mode::immediate) return {};

            // Preserve a fallthrough to the exit that would otherwise
            // charge a new jump to every early break.
            const auto& prev = fn.blocks[cfg.order[after - 1]].end;
            for (const auto* edge : {&prev.yes, &prev.no}) {
                if (edge->block == exit.block && (prev.kind == End::jump || needsCopies(*edge))) return {};
            }
        }
        auto blocks = std::span(cfg.order).subspan(first, last - first + 1);
        // With both a break and a continue, RPO can visit the exit
        // before visiting the latch. Leave the exit and its dominated
        // blocks together; the rotated condition falls through to them.
        std::size_t count = 0;
        for (Id n : blocks) {
            if (split && cfg.dominates(exit.block, n)) continue;
            if (!cfg.dominates(body.block, n)) return {};
            selected[count++] = n;
        }
        return selected.first(count);
    }

    std::vector<Id> layout() const {
        if (!optimize || cfg.order.size() < 4) return cfg.order;
        std::vector<Id> order;
        order.reserve(cfg.order.size());
        std::vector<bool> moved(fn.blocks.size());
        // The inner latch can follow the outer latch in RPO. Visit
        // the inner body at its header even then, skipping already
        // scheduled blocks. Bound recursion independently of RPO size.
        auto append = [&](auto&& self, std::span<const Id> region, unsigned depth) -> void {
            for (Id b : region) {
                if (moved[b]) continue;
                moved[b] = true;
                if (depth < 32) {
                    std::array<Id, 32> selected;
                    auto body = loopBody(b, selected);
                    if (!body.empty() && std::ranges::none_of(body, [&](Id n) { return moved[n]; }))
                        self(self, body, depth + 1);
                }
                order.push_back(b);
            }
        };
        append(append, cfg.order, 0);
        return order;
    }

  public:
    Emitter(const Function& f, vm::Program& p, Lowering mode)
        : fn(f), p(p), optimize(mode == Lowering::optimized), cfg(f), frame(f, cfg, mode),
          labels(fn.blocks.size(), none) {}

    void run() {
        const Index entry = pc();
        const auto order = layout();
        for (std::size_t i = 0; i < order.size(); ++i) {
            const auto b = order[i];
            const auto next = i + 1 < order.size() ? order[i + 1] : none;
            labels[b] = pc();
            const auto& block = fn.blocks[b];
            instructions(b);
            const auto& t = block.end;
            switch (t.kind) {
            case End::missing:
                throw std::logic_error("missing terminator after verification");
            case End::jump:
                jump(t.yes, next);
                break;
            case End::branch:
                branch(block, next);
                break;
            case End::ret:
                if (t.value != none) move(vm::local(0), frame.value[t.value]);
                emit(Op::RET);
                break;
            case End::trap:
                emit({Op::TRAP, frame.value[t.value]});
                break;
            }
        }
        for (const auto& [ins, block] : fixups)
            p.code[ins].extra = labels[block];
        if (optimize) {
            for (const auto& fixup : fixups)
                shortcut(fixup.first);
        }
        if (Word(frame.slots) + p.globals.size() + vm::globalBase > none)
            throw std::length_error("VM function and globals cannot fit in address space");
        p.functions.push_back({entry, frame.slots});
    }
};
} // namespace

vm::Program lower(const Module& module, bool optimize) {
    return lower(module, optimize ? Lowering::optimized : Lowering::reference);
}

vm::Program lower(const Module& module, Lowering mode) {
    verify(module);
    vm::Program program;
    program.globals = module.globals;
    program.entry = module.entry;
    for (const auto& fn : module.functions)
        Emitter(fn, program, mode).run();
    // A selected memory instruction can replace a previously emitted
    // IADD3. Declare only the extensions present in the final image.
    for (const auto& i : program.code) program.extensions |= vm::signature(i.op).feature;
    return program;
}
} // namespace advcc::ir
