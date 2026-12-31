#include "advcc/analysis.hpp"
#include "advcc/optimize.hpp"
#include "sys_probe.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace advcc::ir;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
Id local(Function& f, Index offset, Id block = 0) {
    return f.emit(block, {Kind::local, Type::pointer, offset});
}

void store(Function& f, Id block, Id address, Id value) {
    f.emit(block, {Kind::store, Type::unit, 0, {address, value}});
}

Id load(Function& f, Id block, Id address, Type type = Type::i64) {
    return f.emit(block, {Kind::load, type, 0, {address}});
}

void checkPromotion(Module& m, Index count) {
    verify(m);
    CHECK(promote(m.functions.front()) == count);
    verify(m);
}

// Preserve both existing edge arguments when two arcs take different values
// to the very same target. A third incoming edge needs a zero value.
void duplicateEdges() {
    Module m;
    auto& f = m.functions.emplace_back("diamond", Type::i64);
    f.locals = 2;
    f.scalars = {0, 1};
    Id left = f.addBlock(), right = f.addBlock(), merge = f.addBlock();
    Id cond = f.parameter(0, Type::mask);
    Id x = local(f, 0), dead = local(f, 1);
    Id one = f.constant(0, 1), two = f.constant(0, 2);
    f.branch(0, cond, {left}, {right});

    // All uses of slot zero must agree even when its address is recomputed.
    store(f, left, local(f, 0, left), one);
    store(f, left, dead, two);
    f.branch(left, cond, {merge, {two}}, {merge, {load(f, left, x)}});
    store(f, right, dead, one);
    f.jump(right, merge, {one});

    Id original = f.parameter(merge, Type::i64);
    store(f, merge, dead, one);
    Id result = f.compute(merge, Op::ADD, Type::i64, {original, load(f, merge, x)});
    f.ret(merge, result);

    checkPromotion(m, 2);
    CHECK(f.locals == 0 && f.scalars.empty());
    CHECK(f.blocks[left].code.empty() && f.blocks[right].code.empty());
    const auto& params = f.blocks[merge].parameters;
    CHECK(params.size() == 2 && params[0] == original && f.nodes[result].inputs == params);
    CHECK(f.blocks[left].end.yes.arguments == (std::vector<Id>{two, one}));
    CHECK(f.blocks[left].end.no.arguments == (std::vector<Id>{one, one}));
    const auto& fallback = f.blocks[right].end.yes.arguments;
    CHECK(fallback[0] == one && f.nodes[fallback[1]].kind == Kind::constant);
    CHECK(f.nodes[fallback[1]].type == Type::i64 && f.nodes[fallback[1]].data == 0);
    // The second slot is killed at the join. No dead phi should have been added.
    CHECK(promote(f) == 0);
}

void nestedLoops() {
    Module m;
    auto& f = m.functions.emplace_back("nested", Type::i64);
    f.locals = 1;
    f.scalars = {0};
    Id outer = f.addBlock(), inner = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    Id x = local(f, 0), one = f.constant(0, 1);
    Id again = f.parameter(0, Type::mask);
    store(f, 0, x, one);
    f.jump(0, outer);
    f.branch(outer, again, {inner}, {done});
    f.branch(inner, again, {body}, {outer});
    Id add = f.compute(body, Op::ADD, Type::i64, {load(f, body, x), one});
    store(f, body, x, add);
    f.jump(body, inner);
    f.ret(done, load(f, done, x));

    checkPromotion(m, 1);
    CHECK(f.blocks[outer].parameters.size() == 1 && f.blocks[inner].parameters.size() == 1);
    Id a = f.blocks[outer].parameters[0], b = f.blocks[inner].parameters[0];
    CHECK(f.blocks[0].end.yes.arguments.at(0) == one);
    CHECK(f.blocks[outer].end.yes.arguments.at(0) == a);
    CHECK(f.blocks[inner].end.no.arguments.at(0) == b);
    CHECK(f.nodes[add].inputs.at(0) == b);
    CHECK(f.blocks[body].end.yes.arguments.at(0) == add);
    CHECK(f.blocks[done].end.value == a);
}

// Two independent entries to the cycle. Each may observe the other's write.
void irreducible() {
    Module m;
    auto& f = m.functions.emplace_back("cycle", Type::mask);
    f.locals = 1;
    f.scalars = {0};
    Id a = f.addBlock(), b = f.addBlock(), exit = f.addBlock();
    Id condition = f.parameter(0, Type::mask);
    Id x = local(f, 0);
    store(f, 0, x, condition);
    f.branch(0, condition, {a}, {b});
    auto turn = [&](Id from, Id to) {
        Id flipped = f.compute(from, Op::NOT, Type::mask, {load(f, from, x, Type::mask)});
        store(f, from, x, flipped);
        f.branch(from, load(f, from, x, Type::mask), {to}, {exit});
        return flipped;
    };
    Id va = turn(a, b);
    Id vb = turn(b, a);
    f.ret(exit, load(f, exit, x, Type::mask));

    checkPromotion(m, 1);
    for (Id block : {a, b, exit}) {
        CHECK(f.blocks[block].parameters.size() == 1);
        CHECK(f.nodes[f.blocks[block].parameters[0]].type == Type::mask);
    }
    CHECK(f.blocks[0].end.yes.arguments.at(0) == condition);
    CHECK(f.blocks[0].end.no.arguments.at(0) == condition);
    for (auto [block, value] : {std::pair{a, va}, std::pair{b, vb}}) {
        CHECK(f.blocks[block].end.value == value);
        CHECK(f.blocks[block].end.yes.arguments.at(0) == value);
        CHECK(f.blocks[block].end.no.arguments.at(0) == value);
        CHECK(f.nodes[value].inputs == f.blocks[block].parameters);
    }
    CHECK(f.blocks[exit].end.value == f.blocks[exit].parameters.at(0));
}

void escapesAndPacking() {
    Module m;
    auto& f = m.functions.emplace_back("escape", Type::pointer);
    f.locals = 10;
    f.scalars = {9, 7, 6, 5, 4, 1, 0};
    Id join = f.addBlock();
    Id pointer = local(f, 0), integer = local(f, 1);
    Id array = local(f, 2), second = local(f, 3);
    Id pointee = local(f, 4), mixed = local(f, 5), host = local(f, 6);
    Id shared = local(f, 7), unlisted = local(f, 8), escaped = local(f, 9);
    Id value = f.constant(0, 7);
    store(f, 0, pointer, pointee);
    Id p = load(f, 0, pointer, Type::pointer);
    Id v = load(f, 0, p);
    store(f, 0, integer, v);
    store(f, 0, unlisted, load(f, 0, integer));
    f.compute(0, Op::ADD, Type::pointer, {array, f.constant(0, 1)});
    store(f, 0, mixed, value);
    load(f, 0, mixed, Type::u64);
    probes::emit(f, 0, Type::unit, 0, {local(f, 6)});
    f.jump(0, join, {shared});
    f.parameter(join, Type::pointer);
    f.ret(join, escaped);

    checkPromotion(m, 2);
    CHECK(f.locals == 9 && f.scalars == (std::vector<Index>{2, 3, 4, 5, 7}));
    CHECK(f.nodes[array].data == 0 && f.nodes[second].data == 1);
    CHECK(f.nodes[pointee].data == 2 && f.nodes[mixed].data == 3);
    CHECK(f.nodes[host].data == 4 && f.nodes[shared].data == 5);
    CHECK(f.nodes[unlisted].data == 6 && f.nodes[escaped].data == 7);
    CHECK(f.nodes[v].inputs.at(0) == pointee);
}

void exposedCell() {
    // The first promotion removes a pointer variable and exposes the
    // pointee's uses. A real escape still has to keep its stack slot.
    for (bool escapes : {false, true}) {
        Module m;
        auto& f = m.functions.emplace_back("exposed", Type::i64);
        f.locals = 2;
        f.scalars = {0, 1};
        Id arg = f.parameter(0, Type::i64);
        Id x = local(f, 0), p = local(f, 1);
        store(f, 0, p, x);
        Id target = load(f, 0, p, Type::pointer);
        store(f, 0, target, arg);
        if (escapes) {
            auto one = f.constant(0, 1, Type::u64);
            f.emit(0, {Kind::system, Type::u64, 0, {one, target, one}});
        }
        f.ret(0, load(f, 0, target));
        auto reports = optimize(m, 2);
        CHECK(f.locals == Index(escapes));
        CHECK(std::ranges::any_of(reports, [](const auto& r) { return r.pass == "promote-local"; }) ==
              !escapes);
        if (!escapes) CHECK(f.blocks.front().end.value == arg);
    }
}

void deepGraph() {
    Module m;
    auto& f = m.functions.emplace_back("chain", Type::pointer);
    f.locals = 2;
    f.scalars = {0, 1};
    Id a = local(f, 0), b = local(f, 1);
    Id val = load(f, 0, a, Type::pointer);
    Id block = 0;
    for (int i = 0; i < 16000; ++i) {
        Id next = f.addBlock();
        store(f, block, b, val);
        f.jump(block, next);
        block = next;
        val = load(f, block, local(f, 1, block), Type::pointer);
    }
    f.ret(block, val);
    // Unreachable and intentionally unterminated. This use must not affect escape analysis.
    Id unused = f.addBlock();
    f.compute(unused, Op::MOV, Type::pointer, {a});

    checkPromotion(m, 2);
    const Node& result = f.nodes[f.blocks[block].end.value];
    CHECK(result.type == Type::pointer && result.kind == Kind::constant && result.data == 0);
    CHECK(f.blocks[0].code.size() == 1);
}

} // namespace

int main() {
    duplicateEdges();
    nestedLoops();
    irreducible();
    escapesAndPacking();
    exposedCell();
    deepGraph();
    std::cout << "SSA promotion checks passed\n";
}
