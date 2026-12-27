#include "advcc/analysis.hpp"
#include "closed.hpp"

#include <algorithm>
#include <optional>
#include <span>

namespace advcc::ir::detail {
namespace {

struct Fact {
    enum State { unknown, constant, function, global, varying } state = unknown;
    Word data = 0;

    bool fixed() const { return state == constant || state == function || state == global; }
    bool operator==(const Fact&) const = default;
};

// Each formal has one fact for the entire program. A forwarded entry
// parameter carries its caller's fact to the callee, even around recursive
// cycles. A slot changes at most twice, unknown -> one value -> varying.
struct Arguments {
    Module& m;
    std::vector<std::size_t> first;
    std::vector<Fact> facts;
    std::vector<std::vector<std::size_t>> forwards;
    std::vector<std::size_t> pending, callbacks;
    std::vector<std::pair<Id, Id>> calls;
    std::vector<bool> exposed;

    explicit Arguments(Module& module)
        : m(module), first(m.functions.size() + 1), exposed(m.functions.size()) {
        for (Id i = 0; i < m.functions.size(); ++i)
            first[i + 1] = first[i] + m.functions[i].blocks[0].parameters.size();
        facts.resize(first.back());
        forwards.resize(first.back());
    }

    std::optional<std::size_t> parameter(Id caller, Id value) const {
        const auto& f = m.functions[caller];
        const auto& params = f.blocks[0].parameters;
        const auto& n = f.nodes[value];
        if (n.kind != Kind::parameter || n.data >= params.size() || params[n.data] != value) return {};
        return first[caller] + n.data;
    }

    void merge(std::size_t slot, Fact input) {
        auto& fact = facts[slot];
        if (fact.state == Fact::varying || fact == input) return;
        fact = fact.state == Fact::unknown ? input : Fact{Fact::varying};
        pending.push_back(slot);
    }

    void expose(Id i) {
        if (exposed[i]) return;
        exposed[i] = true;
        for (auto j = first[i]; j < first[i + 1]; ++j)
            merge(j, {Fact::varying});
    }

    bool collect(const Compilation& program) {
        expose(m.entry);
        if (program.initializer != none) expose(program.initializer);
        for (Index cell : program.functionCells)
            if (Word target = m.globals[cell]) expose(functionNumber(target) - 1);

        for (Id i = 0; i < m.functions.size(); ++i) {
            const auto& f = m.functions[i];
            const CFG cfg(f);
            for (Id b : cfg.order) {
                for (Id id : f.blocks[b].code) {
                    const auto& n = f.nodes[id];
                    if (n.kind == Kind::function) expose(Id(n.data));
                    if (n.kind == Kind::callIndirect) {
                        // An opaque CALLR could enter any private function
                        // without using the formal list checked below. Never
                        // infer its target from an initial memory value or SYS.
                        Id callee = n.inputs.front();
                        if (f.nodes[callee].kind == Kind::function) continue;
                        auto source = parameter(i, callee);
                        if (!source) return false;
                        callbacks.push_back(*source);
                    }
                    if (n.kind != Kind::call) continue;
                    calls.emplace_back(i, id);
                    for (std::size_t j = 0; j < n.inputs.size(); ++j) {
                        auto slot = first[n.data] + j;
                        Id arg = n.inputs[j];
                        const auto& v = f.nodes[arg];
                        if (v.kind == Kind::constant)
                            merge(slot, {Fact::constant, v.data});
                        else if (v.kind == Kind::function)
                            merge(slot, {Fact::function, v.data});
                        else if (v.kind == Kind::global)
                            merge(slot, {Fact::global, v.data});
                        else if (auto source = parameter(i, arg))
                            forwards[*source].push_back(slot);
                        else
                            merge(slot, {Fact::varying});
                    }
                }
            }
        }
        return true;
    }

    void flow() {
        while (!pending.empty()) {
            auto source = pending.back();
            pending.pop_back();
            for (auto dest : forwards[source])
                merge(dest, facts[source]);
        }
    }

    bool solve() {
        flow();
        // A cycle with no incoming fact provides no usable proof.
        for (std::size_t j = 0; j < facts.size(); ++j)
            if (facts[j].state == Fact::unknown) merge(j, {Fact::varying});
        flow();
        for (auto slot : callbacks)
            if (facts[slot].state != Fact::function) return false;
        return std::ranges::any_of(facts, &Fact::fixed);
    }

    void rewrite(std::vector<PassReport>& reports) {
        // Only constants, symbolic addresses and other proven formals
        // disappear here. The computations of all other arguments remain.
        for (auto [caller, id] : calls) {
            auto& call = m.functions[caller].nodes[id];
            std::size_t kept = 0;
            for (std::size_t j = 0; j < call.inputs.size(); ++j)
                if (!facts[first[call.data] + j].fixed()) call.inputs[kept++] = call.inputs[j];
            call.inputs.resize(kept);
        }
        std::vector<Id> constants;
        for (Id i = 0; i < m.functions.size(); ++i) {
            auto& f = m.functions[i];
            auto& entry = f.blocks[0];
            auto slots = std::span(facts).subspan(first[i], entry.parameters.size());
            if (std::ranges::none_of(slots, &Fact::fixed)) continue;
            const auto before = size(f);
            constants.clear();
            std::size_t kept = 0;
            for (std::size_t j = 0; j < entry.parameters.size(); ++j) {
                Id id = entry.parameters[j];
                auto& n = f.nodes[id];
                auto fact = slots[j];
                if (!fact.fixed()) {
                    n.data = kept;
                    entry.parameters[kept++] = id;
                } else {
                    // Reuse the SSA ID, preserving the original type. Insert
                    // before the first use, dominating every reachable block.
                    const auto kind = fact.state == Fact::function ? Kind::function
                                      : fact.state == Fact::global ? Kind::global
                                                                   : Kind::constant;
                    n = {kind, n.type, fact.data};
                    constants.push_back(id);
                }
            }
            entry.parameters.resize(kept);
            entry.code.insert(entry.code.begin(), constants.begin(), constants.end());
            reports.push_back({f.name, "arguments", before, before + constants.size()});
        }
    }
};
} // namespace

void finishProgram(Compilation& result) {
    pruneFunctions(result);
    auto& m = result.module;
    if (m.functions.size() < 2) return;
    bool callbacks;
    {
        Arguments args(m);
        if (!args.collect(result) || !args.solve()) return;
        callbacks = !args.callbacks.empty();
        args.rewrite(result.passes);
    }
    // Known callbacks now have a direct symbol operand. Resolve first so
    // one simplification pass folds both dead branches and unused symbols.
    if (callbacks) resolveCallbacks(m, result.passes);
    verify(m);
    simplify(m, result.passes);
    verify(m);
    retryTailCalls(m, result.passes);
    pruneFunctions(result);
}

} // namespace advcc::ir::detail
