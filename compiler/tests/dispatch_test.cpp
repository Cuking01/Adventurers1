#include "advcc/analysis.hpp"
#include "advcc/image.hpp"
#include "advcc/link.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>

using namespace advcc;
using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
bool indirect(const Compilation& c) {
    const auto& entry = c.module.functions[c.module.entry];
    for (Id b : CFG(entry).order)
        for (Id id : entry.blocks[b].code)
            if (entry.nodes[id].kind == Kind::callIndirect) return true;
    return false;
}

Compilation script(std::string source, bool closed = true) {
    CompileOptions options;
    options.optimization = closed ? 2 : 0;
    auto c = compile({"policy.cpp", "using U=unsigned long long;\n" + source}, options);
    if (!closed) {
        c.passes = optimize(c.module, 2);
        pruneFunctions(c);
    }
    verify(c.module);
    return c;
}

void knownObject() {
    const std::string source = R"(
        struct Pad { U marker=7; };
        struct Action { U bias=3; virtual U add(U)const=0; virtual U mix(U)const=0; };
        struct Unit: Pad,Action {
            U add(U v)const override { return v+bias; }
            U mix(U v)const override { return (v^bias)*7; }
        };
        U decide(U x,U y){
            Unit d;
            d.bias=x;
            Action& a=d;
            for(U i=0;i<5;++i)y=a.add(y);
            return y;
        }
    )";
    auto open = script(source, false), closed = script(source);
    CHECK(indirect(open) && !indirect(closed));
    CHECK(closed.module.functions[closed.module.entry].locals == 0);
    auto original = lower(open.module), optimized = lower(closed.module);
    CHECK(optimized.code.size() < original.code.size());
    // Public IR still observes a later change to the dispatch table.
    auto method = std::ranges::find(open.module.functions, "Unit::mix", &Function::name);
    CHECK(method != open.module.functions.end());
    for (auto i : open.functionCells)
        if (open.module.globals[i]) open.module.globals[i] = Word(method - open.module.functions.begin()) + 1;
    vm::Machine before(original), after(optimized), swapped(lower(open.module));
    std::mt19937_64 rng(305);
    for (unsigned round = 0; round < 1024; ++round) {
        Word x = rng(), y = rng(), z = y;
        for (int i = 0; i < 5; ++i)
            z = (z ^ x) * 7;
        for (auto* vm : {&before, &after, &swapped}) {
            vm->entryFrame()[1] = x;
            vm->entryFrame()[2] = y;
            CHECK(vm->execute());
            CHECK(vm->entryFrame()[0] == (vm == &swapped ? z : y + 5 * x));
        }
    }
}

void linkedMembers() {
    auto object = [](std::string code, std::string name) {
        return compileObject({"module.cpp", "using U=unsigned long long;\n" + code}, std::array{name});
    };
    auto policy = object(R"(
        U dead(){return 42;}
        struct Pad { U seed=3; };
        struct Action { U bias=0; virtual U apply(U)const=0; };
        struct Unit: Pad,Action {
            U apply(U v)const override{return v+bias*seed;}
        };
        U (Unit::*fn)(U)const=&Action::apply;
        U tick=0;
        U step(U x){Unit d; d.bias=++tick; return (d.*fn)(x);}
    )",
                         "step");
    auto team = object(R"(
        extern U first(U);extern U second(U);
        U decide(U x){U a=first(x);U b=second(x);U c=first(x);return 100*a+10*b+c;}
    )",
                       "decide");
    std::array plan{LinkInstance{"team", &team, {{"first", {"a", "step"}}, {"second", {"b", "step"}}}},
                    LinkInstance{"a", &policy}, LinkInstance{"b", &policy}};
    for (unsigned level : {0u, 1u, 2u}) {
        auto result = advcc::link(plan, {"team", "decide"}, level);
        CHECK(result.initializer == none);
        CHECK(result.functionCells.size() == policy.functionCells.size() * 2);
        unsigned adjusted = 0;
        for (auto i : result.functionCells) {
            auto bits = result.module.globals.at(i);
            if (!bits) continue;
            CHECK(functionNumber(bits) && functionNumber(bits) <= result.module.functions.size());
            adjusted += bool(bits >> 32);
        }
        CHECK(adjusted == 2);
        if (level == 2)
            CHECK(std::ranges::find(result.passes, "dispatch", &PassReport::pass) != result.passes.end());
        std::stringstream bytes;
        writeImage(bytes, buildImage(result, level != 0));
        vm::Machine vm(readImage(bytes).program);
        for (Word i = 0; i < 80; ++i) {
            Word x = i * i + 5;
            vm.entryFrame()[1] = x;
            CHECK(vm.execute());
            CHECK(vm.entryFrame()[0] ==
                  100 * (x + 3 * (2 * i + 1)) + 10 * (x + 3 * (i + 1)) + x + 3 * (2 * i + 2));
        }
    }
}

enum class Mode { normal, mutableCell, mutableDelta, raw, host, mismatch, alias };
Compilation fixture(Mode mode) {
    Object o;
    auto& m = o.module;
    m.globals = {1, 9, 2, 0, 0};
    o.functionCells = {0, 2};
    for (Word amount : {10, 20}) {
        auto& fn = m.functions.emplace_back("compute", Type::u64);
        auto input = fn.parameter(0, mode == Mode::mismatch ? Type::i64 : Type::u64);
        fn.ret(0, fn.compute(0, Op::ADD, Type::u64, {input, fn.constant(0, amount)}));
    }
    auto& f = m.functions.emplace_back("decide", Type::u64);
    Id x = f.parameter(0, Type::u64);
    auto global = [&](Index i) { return f.emit(0, {Kind::global, Type::pointer, i}); };
    auto store = [&](Id b, Id p, Id value) { f.emit(b, {Kind::store, Type::unit, 0, {p, value}}); };
    Id first = global(1), delta = global(2), second = global(3), mark = global(5);
    Id replace = f.emit(0, {Kind::function, Type::pointer, 1});
    store(0, mark, x);
    if (mode == Mode::host) {
        m.systems.push_back({"tick", {}, Type::unit});
        f.emit(0, {Kind::system, Type::unit});
    }
    if (mode == Mode::raw) store(0, f.parameter(0, Type::pointer), replace);
    Id table = first, block = 0;
    if (mode == Mode::alias) {
        f.locals = 1;
        Id a = f.emit(0, {Kind::local, Type::pointer});
        Id b = f.emit(0, {Kind::local, Type::pointer});
        Id change = f.addBlock();
        block = f.addBlock();
        store(0, a, first);
        f.branch(0, x, {change}, {block});
        store(change, b, second);
        f.jump(change, block);
        table = f.emit(block, {Kind::load, Type::pointer, 0, {a}});
    }
    auto target = f.emit(block, {Kind::load, Type::pointer, 0, {table}});
    auto adjustment = f.emit(block, {Kind::load, Type::i64, 0, {delta}});
    auto value = f.emit(block, {Kind::callIndirect, Type::u64, 0, {target, x}});
    if (mode == Mode::mutableCell) store(block, first, replace);
    if (mode == Mode::mutableDelta) store(block, delta, x);
    f.ret(block, f.compute(block, Op::ADD, Type::u64, {value, adjustment}));
    o.symbols = {{"decide", SymbolKind::function, 2, 0, "entry"}};
    const std::array plan{LinkInstance{"root", &o}};
    return advcc::link(plan, {"root", "decide"}, 2);
}

void boundaries() {
    using enum Mode;
    for (auto mode : {normal, mutableCell, mutableDelta, alias, mismatch}) {
        auto c = fixture(mode);
        CHECK(indirect(c) == (mode != normal && mode != mutableDelta));
        vm::Machine vm(lower(c.module));
        for (Word x = 0; x < 20; ++x) {
            vm.entryFrame()[1] = x;
            CHECK(vm.execute());
            Word bias = (x && (mode == mutableCell || mode == alias)) ? 20 : 10;
            Word delta = mode == mutableDelta && x ? x - 1 : 9;
            CHECK(vm.entryFrame()[0] == x + bias + delta);
        }
    }
    auto r = fixture(raw);
    CHECK(indirect(r));
    vm::Machine write(lower(r.module));
    write.entryFrame()[1] = 5;
    write.entryFrame()[2] = 0;
    CHECK(write.execute().fault == vm::Fault::address && write.memory()[5] == 5);
    write.entryFrame()[2] = 1;
    CHECK(write.execute() && write.entryFrame()[0] == 34);
    auto h = fixture(host);
    CHECK(indirect(h));
    vm::Machine call(lower(h.module), {}, {{0, 0, 1, [](auto, auto) { return false; }}});
    call.entryFrame()[1] = 27;
    CHECK(call.execute().fault == vm::Fault::system && call.memory()[5] == 27);
}

void retainedBody() {
    std::string text = "U compute(U x){";
    for (int i = 0; i < 22; ++i)
        text += "x*=x;";
    text += "return x;} U (*rate)(U)=compute; U decide(U x){return rate(x);}";
    auto open = script(text, false), closed = script(text);
    CHECK(!indirect(closed));
    CHECK(lower(closed.module).code.size() <= lower(open.module).code.size());
}
} // namespace

int main() {
    knownObject();
    linkedMembers();
    boundaries();
    retainedBody();
    std::cout << "Closed dispatch checks passed\n";
}
