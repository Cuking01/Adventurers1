#include "advcc/analysis.hpp"

#include "opcodes.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <queue>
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

// The reserved prefix (ABI cells and addressable objects) cannot be recycled.
// The middle holds transient values. The suffix is shared by successive calls,
// parallel copy cycles, and instructions dereferencing a pointer literal.
struct Frame {
    std::vector<Operand> value;
    Index objects;
    Index scratch;
    Index slots;

    Frame(const Function& fn, const CFG& cfg, bool optimize)
        : value(fn.nodes.size()),
          objects(checked((fn.result != Type::unit) + fn.blocks[0].parameters.size())),
          scratch(checked(Word(objects) + fn.locals)), slots(0) {
        allocate(fn, cfg, optimize);
        slots = scratch;
    }

    void reserve(Word count) { slots = std::max(slots, checked(scratch + count)); }

  private:
    using Position = std::size_t;

    void allocate(const Function& fn, const CFG& cfg, bool optimize) {
        std::vector<Position> last(fn.nodes.size()), end(fn.blocks.size());
        Position position = 0;
        for (Id b : cfg.order) {
            const auto& block = fn.blocks[b];
            ++position; // simultaneous parameter definitions
            for (Id id : block.code) {
                const auto& n = fn.nodes[id];
                ++position; // read inputs before assigning the result
                for (std::size_t i = 0; i < n.inputs.size(); ++i) {
                    const auto input = n.inputs[i];
                    if (i == 0 && (n.kind == Kind::load || n.kind == Kind::store) &&
                        fn.nodes[input].kind == Kind::local)
                        continue; // direct frame access needs no address materialization
                    last[input] = position;
                }
                ++position;
            }
            end[b] = ++position;
            if (block.end.value != none) last[block.end.value] = position;
            for (Id input : block.end.yes.arguments)
                last[input] = position;
            for (Id input : block.end.no.arguments)
                last[input] = position;
        }

        using Interval = std::pair<Position, Index>;
        std::priority_queue<Interval, std::vector<Interval>, std::greater<>> active;
        std::vector<Index> free;
        auto expire = [&] {
            while (!active.empty() && active.top().first < position) {
                free.push_back(active.top().second);
                active.pop();
            }
        };
        auto allocateValue = [&](Id id) {
            const auto& n = fn.nodes[id];
            if (n.type == Type::unit) return;
            if (n.kind == Kind::constant || n.kind == Kind::global) {
                value[id] = vm::imm(n.data);
            } else if (n.kind == Kind::function) {
                value[id] = vm::imm(n.data + 1);
            } else if (n.kind != Kind::local || last[id]) {
                Index slot;
                if (free.empty()) {
                    slot = scratch;
                    scratch = checked(Word(scratch) + 1);
                } else {
                    slot = free.back();
                    free.pop_back();
                }
                value[id] = vm::local(slot);
                if (optimize) active.emplace(std::max(position, last[id]), slot);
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
            for (Id id : block.parameters) {
                if (!b)
                    value[id] = vm::local((fn.result != Type::unit) + fn.nodes[id].data);
                else
                    allocateValue(id);
            }
            for (Id id : block.code) {
                position += 2;
                expire();
                if (optimize && block.end.kind == End::ret && block.end.value == id &&
                    block.code.back() == id && fn.nodes[id].kind != Kind::constant &&
                    fn.nodes[id].kind != Kind::function && fn.nodes[id].kind != Kind::global)
                    value[id] = vm::local(0);
                else
                    allocateValue(id);
            }
            ++position;
        }
    }
};

class Emitter {
    const Function& fn;
    vm::Program& p;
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

    Operand dereference(Id id) {
        const auto& n = fn.nodes[id];
        if (n.kind == Kind::local) return vm::local(frame.objects + n.data);
        if (n.kind == Kind::global) return vm::absolute(n.data);
        const auto pointer = frame.value[id];
        if (pointer.mode == vm::Mode::local) return vm::indirect(pointer.value);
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
        for (std::size_t i = 0; i < args.size(); ++i)
            move(vm::local(Word(base) + returns + i), frame.value[args[i]]);
        if (node.kind == Kind::callIndirect)
            emit(I::callIndirect(frame.value[node.inputs[0]], base));
        else if (node.kind == Kind::system)
            emit(I::sys(checked(node.data), base));
        else
            emit(I::call(checked(node.data), base));
        if (returns) move(dest, vm::local(base));
    }

    void instruction(Id id) {
        const auto& n = fn.nodes[id];
        const auto dest = frame.value[id];
        switch (n.kind) {
        case Kind::parameter:
        case Kind::constant:
        case Kind::global:
        case Kind::function:
            break;
        case Kind::local:
            if (dest.mode != vm::Mode::unused) emit({Op::LEA, dest, vm::local(frame.objects + n.data)});
            break;
        case Kind::compute: {
            p.extensions |= vm::signature(n.op).feature;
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
        case Kind::call:
        case Kind::callIndirect:
        case Kind::system:
            call(n, dest);
            break;
        }
    }

    // Edge arguments are simultaneous assignments. Emit an assignment only
    // after all reads of its destination have completed. If all remaining
    // destinations are needed, only cycles remain. Save one source to break
    // a cycle; finish it before reusing the scratch cell.
    void copies(const Edge& edge) {
        if (edge.arguments.empty()) return;
        struct Copy {
            Operand source;
            std::size_t readers = 0;
        };
        std::map<Index, Copy> pending;
        const auto& params = fn.blocks[edge.block].parameters;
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

    void jump(const Edge& edge, Id next) {
        copies(edge);
        if (edge.block != next) {
            fixups.emplace_back(pc(), edge.block);
            emit(I::jump(0));
        }
    }

    void branch(const Terminator& t, Id next) {
        const auto condition = frame.value[t.value];
        // Prefer a fallthrough. Copies must execute only on their own edge,
        // after the condition has been read (it may share a parameter slot).
        const bool fallYes = t.yes.block == next || (t.no.block != next && t.no.arguments.empty());
        const Edge& fall = fallYes ? t.yes : t.no;
        const Edge& taken = fallYes ? t.no : t.yes;
        const auto at = pc();
        if (taken.arguments.empty()) {
            fixups.emplace_back(at, taken.block);
            emit(I::branch(fallYes ? Op::JZ : Op::JNZ, condition, 0));
        } else {
            emit(I::branch(fallYes ? Op::JNZ : Op::JZ, condition, 0));
            jump(taken, none);
            p.code[at].extra = pc();
        }
        jump(fall, next);
    }

  public:
    Emitter(const Function& f, vm::Program& p, bool optimize)
        : fn(f), p(p), cfg(f), frame(f, cfg, optimize), labels(fn.blocks.size(), none) {}

    void run() {
        const Index entry = pc();
        for (std::size_t i = 0; i < cfg.order.size(); ++i) {
            const auto b = cfg.order[i];
            const auto next = i + 1 < cfg.order.size() ? cfg.order[i + 1] : none;
            labels[b] = pc();
            const auto& block = fn.blocks[b];
            for (Id id : block.code)
                instruction(id);
            const auto& t = block.end;
            switch (t.kind) {
            case End::missing:
                throw std::logic_error("missing terminator after verification");
            case End::jump:
                jump(t.yes, next);
                break;
            case End::branch:
                branch(t, next);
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
        if (Word(frame.slots) + p.globals.size() + 1 > none)
            throw std::length_error("VM function and globals cannot fit in address space");
        p.functions.push_back({entry, frame.slots});
    }
};
} // namespace

vm::Program lower(const Module& module, bool optimize) {
    verify(module);
    vm::Program program;
    program.globals = module.globals;
    program.entry = module.entry;
    for (const auto& fn : module.functions)
        Emitter(fn, program, optimize).run();
    return program;
}
} // namespace advcc::ir
