#include "advcc/analysis.hpp"

#include <random>
#include <stdexcept>
#include <string>

using namespace advcc::ir;
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)
namespace {
void reject(const Module& m) {
    try {
        verify(m);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("invalid module accepted");
}

// entry -> header -> left/right -> join -> header or exit
Module graph() {
    Module m;
    auto& f = m.functions.emplace_back("demo", Type::i64);
    for (int i = 0; i < 6; ++i)
        f.addBlock();
    const Id a = f.parameter(0, Type::i64);
    const Id x = f.parameter(1, Type::i64);
    const Id y = f.parameter(4, Type::i64);
    f.jump(0, 1, {a});
    f.branch(1, x, {2}, {3});
    Id plus = f.compute(2, Op::ADD, Type::i64, {x, a});
    Id minus = f.compute(3, Op::SUB, Type::i64, {x, a});
    f.jump(2, 4, {plus});
    f.jump(3, 4, {minus});
    f.branch(4, y, {1, {y}}, {5});
    f.ret(5, y);
    return m;
}

// Independent oracle for small graphs. Blocking a vertex removes precisely
// the reachable vertices it dominates, regardless of traversal order.
Word reachableWithout(const Function& f, Id blocked) {
    if (blocked == 0) return 0;
    Word seen = 1;
    std::vector<Id> pending{0};
    auto visit = [&](Id b) {
        if (b != blocked && !(seen & (Word(1) << b))) {
            seen |= Word(1) << b;
            pending.push_back(b);
        }
    };
    while (!pending.empty()) {
        const auto& end = f.blocks[pending.back()].end;
        pending.pop_back();
        if (end.kind == End::jump || end.kind == End::branch) visit(end.yes.block);
        if (end.kind == End::branch) visit(end.no.block);
    }
    return seen;
}

void randomDominators() {
    std::mt19937 random(0x1d04);
    for (unsigned trial = 0; trial < 512; ++trial) {
        const Id count = 2 + random() % 63;
        Function f;
        f.blocks.resize(count);
        Id cond = f.parameter(0, Type::u64);
        auto target = [&]() -> Id { return 1 + random() % (count - 1); };
        for (Id b = 0; b < count; ++b) {
            // Alternate long spines and sparse graphs with dead blocks.
            // Include cycles, irreducible regions and duplicate edges.
            if (trial % 2 && b + 1 < count) {
                Edge first{b + 1}, second{target()};
                if (random() % 2) std::swap(first, second);
                f.branch(b, cond, first, second);
            } else if (random() % 4 == 0) {
                f.ret(b);
            } else if (random() % 3 == 0) {
                f.jump(b, target());
            } else {
                const Id first = target(), second = target();
                f.branch(b, cond, {first}, {second});
            }
        }
        const CFG cfg(f);
        CHECK(reachableOrder(f) == cfg.order);
        const Word reachable = reachableWithout(f, none);
        std::vector<Word> dom(count);
        for (Id a = 0; a < count; ++a) {
            Word removed = reachable & ~reachableWithout(f, a);
            for (Id b = 0; b < count; ++b) {
                const bool dominates = removed & (Word(1) << b);
                CHECK(cfg.dominates(a, b) == dominates);
                if (dominates) dom[b] |= Word(1) << a;
            }
        }
        CHECK(cfg.idom[0] == 0);
        for (Id b = 0; b < count; ++b) {
            if (!dom[b]) {
                CHECK(cfg.position[b] == none && cfg.idom[b] == none);
                continue;
            }
            CHECK(cfg.position[b] < cfg.order.size() && cfg.order[cfg.position[b]] == b);
            if (b) {
                const Id parent = cfg.idom[b];
                CHECK(parent < count && parent != b);
                CHECK(dom[b] == (dom[parent] | (Word(1) << b)));
            }
        }
    }
}
} // namespace

int main() {
    randomDominators();
    const auto m = graph();
    verify(m);
    const CFG cfg(m.functions[0]);
    CHECK(cfg.idom == std::vector<Id>({0, 0, 1, 1, 1, 4, none}));
    CHECK(cfg.dominates(1, 5) && !cfg.dominates(2, 5));
    CHECK(!cfg.dominates(6, 6) && cfg.position[6] == none);
    CHECK(dump(m).find("ADD %1 %0") != std::string::npos);
    // A dead block may retain a terminator referring to an old SSA value.
    auto dead = m;
    dead.functions.front().ret(6, 0);
    CHECK(dump(dead).find("b6():\n  unreachable") != std::string::npos);
    auto bad = [&](auto change) {
        auto copy = m;
        change(copy.functions.front());
        reject(copy);
    };
    bad([](auto& f) { f.blocks[1].end.yes.block = 0; });
    bad([](auto& f) { f.blocks[1].end.yes.block = 999; });
    bad([](auto& f) { f.blocks[2].end.yes.arguments = {4}; }); // sibling definition
    bad([](auto& f) { f.blocks[2].end.yes.arguments.clear(); });
    bad([](auto& f) { f.blocks[3].end.yes.arguments = {none}; });
    bad([](auto& f) { f.blocks[4].end.value = 3; });
    bad([](auto& f) { f.nodes[3].inputs[0] = 3; }); // use before def
    bad([](auto& f) { f.nodes[3].op = Op::CMOV; });
    bad([](auto& f) { f.nodes[3] = {Kind::compute, Type::i64, 0, {1}, Op::FILL}; });
    for (auto op : {Op::LDX, Op::STX, Op::JFEQ, Op::JFNLT})
        bad([&](auto& f) { f.nodes[3] = {Kind::compute, Type::i64, 0, {1, 1, 1}, op}; });
    bad([](auto& f) { f.nodes[3].op = Op::JZ; });
    bad([](auto& f) { f.nodes[3].op = Op::LOP3; });
    bad([](auto& f) { f.nodes[3].type = Type::f64; });
    bad([](auto& f) { f.nodes[3] = {Kind::global, Type::pointer, 1}; });
    bad([](auto& f) { f.nodes[3] = {Kind::call, Type::i64, 0, {}}; });
    bad([](auto& f) { f.nodes[3] = {Kind::callIndirect, Type::i64, 0, {1}}; });
    bad([](auto& f) { f.blocks[5].end = {}; });
    bad([](auto& f) { f.blocks[5].end.value = none; });
    bad([](auto& f) { f.blocks[5].code.push_back(3); });
    bad([](auto& f) { f.blocks.clear(); });
    reject({});

    // A generated linear chain doesn't require recursive host stack space.
    Module deep;
    auto& d = deep.functions.emplace_back("chain");
    for (Id i = 0; i < 24000; ++i)
        d.jump(i, d.addBlock());
    d.ret(24000);
    verify(deep);
    // Force compression across the entire chain, also without host recursion.
    d.blocks.back().end = {End::branch, d.parameter(0, Type::u64), {1}, {2}};
    verify(deep);
    const CFG cycle(d);
    for (Id b = 1; b < d.blocks.size(); ++b)
        CHECK(cycle.idom[b] == b - 1);
}
