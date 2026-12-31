#include "advcc/analysis.hpp"
#include "closed.hpp"

#include "opcodes.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace advcc::ir {
namespace {
[[noreturn]] void invalid(const Function& f, const std::string& detail) {
    throw std::invalid_argument("IR in '" + f.name + "': " + detail);
}

Id nextId(std::size_t size) {
    if (size >= none) throw std::length_error("IR index space exhausted");
    return Id(size);
}

void finish(Function& f, Id block, Terminator end) {
    auto& terminator = f.blocks.at(block).end;
    if (terminator.kind != End::missing) invalid(f, "block already terminated");
    terminator = std::move(end);
}
} // namespace

Id Function::addBlock() {
    const Id id = nextId(blocks.size());
    blocks.emplace_back();
    return id;
}

Id Function::parameter(Id block, Type type) {
    auto& params = blocks.at(block).parameters;
    const Id id = nextId(nodes.size());
    nodes.push_back({Kind::parameter, type, params.size()});
    params.push_back(id);
    return id;
}

Id Function::emit(Id block, Node node) {
    auto& b = blocks.at(block);
    if (b.end.kind != End::missing) invalid(*this, "instruction after terminator");
    const Id id = nextId(nodes.size());
    nodes.push_back(std::move(node));
    b.code.push_back(id);
    return id;
}

Id Function::constant(Id block, Word bits, Type type) {
    return emit(block, {Kind::constant, type, bits});
}

Id Function::compute(Id block, Op op, Type type, std::vector<Id> inputs, Word extra) {
    return emit(block, {Kind::compute, type, extra, std::move(inputs), op});
}

void Function::jump(Id block, Id to, std::vector<Id> arguments) {
    finish(*this, block, {End::jump, none, {to, std::move(arguments)}});
}

void Function::branch(Id block, Id condition, Edge yes, Edge no) {
    finish(*this, block, {End::branch, condition, std::move(yes), std::move(no)});
}

void Function::ret(Id block, Id resultId) {
    finish(*this, block, {End::ret, resultId});
}

namespace {
// Simple Lengauer-Tarjan dominators. During this step position is the DFS
// preorder number, and idom still holds each vertex's DFS tree parent.
// Keep the temporary arrays compact even for functions with many dead blocks.
void buildDominators(CFG& cfg) {
    struct Vertex {
        Id block, parent, semi, label;
        Id ancestor = none;
        Id head = none, next = none;
    };
    std::vector<Vertex> dfs(cfg.order.size());
    for (Id block : cfg.order) {
        Id number = cfg.position[block];
        dfs[number] = {block, cfg.position[cfg.idom[block]], number, number};
    }
    // Search the linked portion of the path towards the DFS root. The
    // label names the minimum semidominator along the compressed segment.
    // An explicit stack also handles long chains on a small host stack.
    std::vector<Id> path;
    auto eval = [&](Id v) {
        Id at = v;
        while (dfs[at].ancestor != none && dfs[dfs[at].ancestor].ancestor != none) {
            path.push_back(at);
            at = dfs[at].ancestor;
        }
        while (!path.empty()) {
            auto& child = dfs[path.back()];
            path.pop_back();
            const auto& parent = dfs[child.ancestor];
            if (dfs[parent.label].semi < dfs[child.label].semi) child.label = parent.label;
            child.ancestor = parent.ancestor;
        }
        return dfs[v].label;
    };

    for (Id i = Id(dfs.size()) - 1; i; --i) {
        auto& node = dfs[i];
        for (Id pred : cfg.predecessors[node.block]) {
            Id label = eval(cfg.position[pred]);
            node.semi = std::min(node.semi, dfs[label].semi);
        }

        // Bucket each pending vertex by its semidominator. Once the child
        // is linked, resolve the parent's bucket without scanning subtrees.
        node.next = dfs[node.semi].head;
        dfs[node.semi].head = i;
        node.ancestor = node.parent;
        auto& parent = dfs[node.parent];
        for (Id v = parent.head; v != none; v = dfs[v].next) {
            Id label = eval(v);
            cfg.idom[dfs[v].block] = dfs[label].semi < dfs[v].semi ? dfs[label].block : parent.block;
        }
        parent.head = none;
    }
    // A provisional result is either the semidominator or a vertex with
    // the same immediate dominator, already finalized in preorder.
    for (const auto& v : dfs) {
        Id& dom = cfg.idom[v.block];
        if (dom != dfs[v.semi].block) dom = cfg.idom[dom];
    }
}

struct Visit {
    Id block;
    unsigned next;
};

// Return whether any block was encountered twice. The full CFG also
// records the DFS parents and incoming edges for the dominator pass.
bool discover(const Function& f, std::vector<Id>& order, std::vector<Id>& position, std::vector<Visit>& stack,
              CFG* graph) {
    if (f.blocks.empty()) invalid(f, "no entry block");
    nextId(f.blocks.size());
    // Use an explicit DFS stack so a long chain of generated blocks does not
    // consume the host call stack. Record both arms even if they meet immediately.
    stack.push_back({0, 0});
    Id discovered = 1;
    bool hasJoin = false;
    position[0] = 0;
    while (!stack.empty()) {
        auto& [from, next] = stack.back();
        const auto& end = f.blocks[from].end;
        const unsigned count = end.kind == End::branch ? 2 : end.kind == End::jump ? 1 : 0;
        if (next == count) {
            order.push_back(from);
            stack.pop_back();
            continue;
        }
        const auto to = (next++ == 0 ? end.yes : end.no).block;
        if (to == 0 || to >= f.blocks.size())
            invalid(f, "invalid successor of block " + std::to_string(from));
        if (graph) graph->predecessors[to].push_back(from);
        if (position[to] == none) {
            position[to] = discovered++;
            if (graph) graph->idom[to] = from;
            stack.push_back({to, 0});
        } else {
            hasJoin = true;
        }
    }
    return hasJoin;
}
} // namespace

std::vector<Id> reachableOrder(const Function& f) {
    std::vector<Id> order, position(f.blocks.size(), none);
    std::vector<Visit> stack;
    discover(f, order, position, stack, nullptr);
    std::reverse(order.begin(), order.end());
    return order;
}

CFG::CFG(const Function& f)
    : position(f.blocks.size(), none), predecessors(f.blocks.size()), idom(f.blocks.size(), none),
      children(f.blocks.size()) {
    std::vector<Visit> stack;
    const bool hasJoin = discover(f, order, position, stack, this);
    idom[0] = 0;
    if (hasJoin) buildDominators(*this);
    std::reverse(order.begin(), order.end());
    for (Id i = 0; i < order.size(); ++i)
        position[order[i]] = i;

    for (const Id block : order)
        if (block) children[idom[block]].push_back(block);

    // Index subtrees so verifying a use in a deeply nested block is O(1).
    enter.resize(f.blocks.size(), none);
    leave.resize(f.blocks.size(), none);
    Id number = 0;
    stack.push_back({0, 0});
    while (!stack.empty()) {
        auto& [block, next] = stack.back();
        if (!next) enter[block] = number++;
        if (next < children[block].size())
            stack.push_back({children[block][next++], 0});
        else {
            leave[block] = number;
            stack.pop_back();
        }
    }
}

bool CFG::dominates(Id a, Id b) const {
    if (a >= idom.size() || b >= idom.size() || idom[a] == none || idom[b] == none) return false;
    return enter[a] <= enter[b] && enter[b] < leave[a];
}

namespace {
bool validType(Type type) {
    return type >= Type::unit && type <= Type::mask;
}
} // namespace

void detail::verifyBody(const Module& m, const Function& f) {
    const CFG cfg(f);
    std::unordered_set<Index> scalarSet;
    for (Index offset : f.scalars)
        if (offset >= f.locals || !scalarSet.insert(offset).second) invalid(f, "invalid scalar offset");

    // Definitions dominate uses in RPO. Installing each definition after its
    // inputs are checked rejects forward references inside the same block.
    std::vector<Id> definitions(f.nodes.size(), none);
    for (const Id b : cfg.order) {
        const auto& block = f.blocks[b];
        auto require = [&](bool ok, const char* detail) {
            if (!ok) invalid(f, "block " + std::to_string(b) + ": " + detail);
        };
        auto use = [&](Id id) {
            require(id < f.nodes.size() && cfg.dominates(definitions[id], b), "value does not dominate use");
            const Type type = f.nodes[id].type;
            require(type != Type::unit, "use of void value");
            return type;
        };
        auto check = [&](Id id, Id param) {
            require(id < f.nodes.size() && definitions[id] == none, "invalid or repeated definition");
            const Node& n = f.nodes[id];
            const auto count = n.inputs.size();
            require(validType(n.type), "unknown value type");
            require((param != none) == (n.kind == Kind::parameter), "misplaced parameter");
            for (Id input : n.inputs)
                use(input);
            if (n.kind != Kind::compute) require(n.op == Op::NOP, "unexpected compute opcode");
            if (n.type == Type::unit)
                require(n.kind == Kind::store || n.kind == Kind::call || n.kind == Kind::callIndirect,
                        "expected value");
            switch (n.kind) {
            case Kind::parameter:
                require(!count && n.data == param, "invalid parameter");
                break;
            case Kind::constant:
                require(!count, "invalid constant");
                break;
            case Kind::local:
                require(!count && n.type == Type::pointer && n.data < f.locals, "invalid local address");
                break;
            case Kind::global:
                require(!count && n.type == Type::pointer && n.data && n.data <= m.globals.size(),
                        "invalid global address");
                break;
            case Kind::function:
                require(!count && n.type == Type::pointer && n.data < m.functions.size(),
                        "invalid function pointer");
                break;
            case Kind::compute: {
                auto sig = adventure::vm::signature(n.op);
                require(adventure::vm::isComputation(n.op) && sig.count == count + 1,
                        "invalid computation");
                require(adventure::vm::validComputeControl(n.op, n.data), "invalid compute control");
                break;
            }
            case Kind::load:
                require(count == 1 && use(n.inputs[0]) == Type::pointer, "invalid load");
                break;
            case Kind::store:
                require(count == 2 && n.type == Type::unit && use(n.inputs[0]) == Type::pointer,
                        "invalid store");
                break;
            case Kind::call: {
                require(n.data < m.functions.size(), "unknown function");
                const auto& callee = m.functions[n.data];
                const auto& params = callee.blocks.front().parameters;
                require(callee.result == n.type && count == params.size(), "call signature mismatch");
                for (std::size_t i = 0; i < count; ++i)
                    require(params[i] < callee.nodes.size() &&
                                callee.nodes[params[i]].type == use(n.inputs[i]),
                            "argument type mismatch");
                break;
            }
            case Kind::callIndirect:
                require(count && use(n.inputs[0]) == Type::pointer, "expected function pointer");
                break;
            case Kind::system: {
                require(!n.data && n.type == Type::u64 && count == 3 && use(n.inputs[0]) == Type::u64 &&
                            use(n.inputs[1]) == Type::pointer && use(n.inputs[2]) == Type::u64,
                        "SYS signature mismatch");
                break;
            }
            default:
                invalid(f, "unknown node kind");
            }
            definitions[id] = b;
        };
        for (Id i = 0; i < block.parameters.size(); ++i)
            check(block.parameters[i], i);
        for (Id id : block.code)
            check(id, none);

        auto edge = [&](const Edge& e) {
            const auto& params = f.blocks[e.block].parameters;
            require(e.arguments.size() == params.size(), "edge argument count mismatch");
            for (std::size_t i = 0; i < params.size(); ++i)
                require(params[i] < f.nodes.size() && use(e.arguments[i]) == f.nodes[params[i]].type,
                        "edge type mismatch");
        };
        const auto& t = block.end;
        const auto empty = [](const Edge& e) { return e.block == none && e.arguments.empty(); };
        if (t.kind != End::branch) require(empty(t.no), "unexpected second successor");
        if (t.kind != End::branch && t.kind != End::jump) require(empty(t.yes), "unexpected successor");
        switch (t.kind) {
        case End::jump:
            require(t.value == none, "unexpected jump value");
            edge(t.yes);
            break;
        case End::branch:
            use(t.value);
            edge(t.yes);
            edge(t.no);
            break;
        case End::ret:
            require(f.result == (t.value == none ? Type::unit : use(t.value)), "return type mismatch");
            break;
        case End::trap:
            use(t.value);
            break;
        default:
            invalid(f, "unterminated reachable block " + std::to_string(b));
        }
    }
}

void verify(const Module& module) {
    if (module.entry >= module.functions.size()) throw std::invalid_argument("invalid IR entry");
    for (const auto& f : module.functions)
        if (f.blocks.empty() || !validType(f.result)) invalid(f, "invalid function signature");
    for (const auto& f : module.functions)
        detail::verifyBody(module, f);
}
} // namespace advcc::ir
