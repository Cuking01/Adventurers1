#include "advcc/image.hpp"

#include <algorithm>
#include <array>
#include <iostream>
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
template <class Reference> void run(const Image& image, Reference expected) {
    vm::Machine vm(image.program);
    if (image.initializer != none) CHECK(vm.invoke(image.initializer, 100000));
    for (Word x = 0; x < 128; ++x) {
        vm.entryFrame()[1] = x;
        CHECK(vm.execute());
        CHECK(vm.entryFrame()[0] == expected(x));
    }
}

void closure() {
    Compilation result;
    auto& m = result.module;
    m.entry = 5;
    result.initializer = 3;
    m.globals = {0, 9, 9, 0, 9, Word(-2)};
    // Both 9s in cells 1 and 2 refer to function 8. Cell 4 is plain data.
    // Also register a null slot and repeat a relocation in unsorted order.
    constexpr std::array<Index, 4> cells{2, 3, 1, 1};
    for (Id id = 0; id < 11; ++id) {
        auto& f = m.functions.emplace_back("fn" + std::to_string(id), id == 3 ? Type::unit : Type::u64);
        if (id == 3) {
            Id p = f.emit(0, {Kind::global, Type::pointer, 1});
            Id callback = f.emit(0, {Kind::function, Type::pointer, 6});
            f.emit(0, {Kind::store, Type::unit, 0, {p, callback}});
            f.ret(0);
            continue;
        }
        Id x = f.parameter(0, Type::u64);
        auto indirect = [&](Id ptr) { return f.emit(0, {Kind::callIndirect, Type::u64, 0, {ptr, x}}); };
        auto pointer = [&](Word address) {
            auto p = f.emit(0, {Kind::global, Type::pointer, address});
            return f.emit(0, {Kind::load, Type::pointer, 0, {p}});
        };
        if (id == 5) {
            Id a = pointer(1), b = pointer(2);
            Id sum = f.compute(0, Op::ADD, Type::u64, {indirect(a), indirect(b)});
            Id neq = f.compute(0, Op::NE, Type::mask, {a, b});
            f.ret(0, f.compute(0, Op::SUB, Type::u64, {sum, neq}));
            // Neither a detached node nor code in an unreachable block
            // should keep its targets alive or index the relocation table.
            f.nodes.push_back({Kind::call, Type::u64, 7, {x}});
            f.nodes.push_back({Kind::function, Type::pointer, ~Word(0)});
            Id dead = f.addBlock();
            f.emit(dead, {Kind::function, Type::pointer, 10});
            f.emit(dead, {Kind::call, Type::u64, ~Word(0)});
        } else if (id == 6 || id == 7 || id == 9) {
            // 6 calls 1. The disconnected recursive component 7 <-> 9 dies.
            Word target = id == 6 ? 1 : id == 7 ? 9 : 7;
            f.ret(0, f.emit(0, {Kind::call, Type::u64, target, {x}}));
        } else if (id == 8) {
            // Reachable only via a static table, then takes another address.
            f.ret(0, indirect(f.emit(0, {Kind::function, Type::pointer, 4})));
        } else if (id == 4) {
            f.ret(0, f.compute(0, Op::MUL, Type::u64, {x, f.constant(0, 3)}));
        } else {
            f.ret(0, f.compute(0, Op::ADD, Type::u64, {x, f.constant(0, 1)}));
        }
    }

    const auto before = buildImage(result);
    pruneFunctions(result, cells);
    verify(m);
    CHECK(m.entry == 3 && result.initializer == 1);
    CHECK(m.globals == (std::vector<Word>{0, 6, 6, 0, 9, Word(-2)}));
    CHECK(m.functions[m.entry].blocks[1].code.empty());
    CHECK(result.passes.size() == 1 && result.passes[0].pass == "prune");
    CHECK(result.passes[0].after < result.passes[0].before);
    const auto text = dump(m);
    pruneFunctions(result, cells);
    CHECK(result.passes.size() == 1 && dump(m) == text);
    auto after = buildImage(result);
    CHECK(after.names == (std::vector<std::string>{"fn1", "fn3", "fn4", "fn5", "fn6", "fn8"}));
    CHECK(after.program.code.size() < before.program.code.size());
    auto expected = [](Word x) { return 4 * x + 2; };
    run(before, expected);
    run(after, expected);
    std::stringstream stream;
    writeImage(stream, after);
    run(readImage(stream), expected);
}

void callbacks() {
    constexpr auto source = R"cpp(
        using Callback = int (*)(int);
        int unused(int x) { return x * 17; }
        int inc(int x) { return x + 1; }
        int twice(int x) { return x * 2; }
        Callback table[2] = {inc, twice};
        int odd(int);
        int even(int x) { return x ? odd(x-1) : 1; }
        int odd(int x) { return x ? even(x-1) : 0; }
        Callback make() { return [](int x) { return x + 7; }; }
        int decide(int x) {
            Callback a = table[x & 1], b = make();
            auto bits = reinterpret_cast<unsigned long long>(b);
            Callback restored = reinterpret_cast<Callback>(bits);
            return a(x) + restored(x) + (a == inc ? 10 : 20) + (a != b) + even(x & 7);
        }
    )cpp";
    auto expected = [](Word x) { return (x & 1) ? 3 * x + 28 : 2 * x + 20; };
    for (unsigned level = 0; level < 3; ++level) {
        CompileOptions options;
        options.optimization = level;
        auto compiled = compile({"callbacks.cpp", source}, options);
        auto image = buildImage(compiled, level != 0);
        run(image, expected);
        CHECK((std::ranges::find(image.names, "unused") != image.names.end()) == (level != 2));
        if (level == 2) {
            // The dead body must be gone before promotion, not only from
            // the final image. The global callback table stays live.
            CHECK(!compiled.passes.empty() && compiled.passes.front().pass == "prune");
            CHECK(
                std::ranges::none_of(compiled.passes, [](auto& pass) { return pass.function == "unused"; }));
        }
        if (!level) {
            // The static callback table must outlive public IR optimization
            // and be renumbered together with the copied lambda.
            CHECK(compiled.functionCells.size() == 2);
            auto count = compiled.module.functions.size();
            optimize(compiled.module, 2);
            CHECK(compiled.module.functions.size() == count);
            pruneFunctions(compiled);
            CHECK(compiled.module.functions.size() < count);
            run(buildImage(compiled), expected);
        }
    }
}

void virtualCalls() {
    constexpr auto source = R"cpp(
        int unused() { return 123; }
        struct Left { int width = 7; virtual int read(int x) const = 0; };
        struct Right { int depth = 11; virtual int read(int x) const = 0; };
        struct Both final : Left, Right {
            int read(int x) const override { return width + depth + x; }
        };
        int decide(int x) { Both object; Right* p = &object; return p->read(x); }
    )cpp";
    for (unsigned level : {0u, 2u}) {
        CompileOptions options;
        options.optimization = level;
        auto compiled = compile({"virtual.cpp", source}, options);
        auto image = buildImage(compiled, level != 0);
        CHECK((std::ranges::find(image.names, "unused") != image.names.end()) == !level);
        CHECK(!compiled.functionCells.empty());
        run(image, [](Word x) { return x + 18; });
        optimize(compiled.module, 2);
        pruneFunctions(compiled);
        run(buildImage(compiled), [](Word x) { return x + 18; });
    }
}

void explicitCells() {
    Compilation result;
    auto& m = result.module;
    m.functions.emplace_back("callback").ret(0);
    m.functions.emplace_back("entry").ret(0);
    m.entry = 1;
    m.globals = {1};
    result.functionCells = {0};
    pruneFunctions(result);
    CHECK(m.functions.size() == 2);
    // A caller providing its own list can treat the same cell as ordinary data.
    pruneFunctions(result, {});
    CHECK(m.functions.size() == 1 && m.entry == 0);
}

void nullPointer() {
    Compilation result;
    auto& m = result.module;
    m.functions.emplace_back("unused").ret(0);
    auto& f = m.functions.emplace_back("entry");
    m.entry = 1;
    Id null = f.constant(0, 0, Type::pointer);
    f.emit(0, {Kind::callIndirect, Type::unit, 0, {null}});
    f.ret(0);
    pruneFunctions(result, {});
    CHECK(m.functions.size() == 1 && m.entry == 0);
    vm::Machine vm(lower(m));
    CHECK(vm.execute().fault == vm::Fault::functionPointer);
}

void invalidRelocations() {
    Compilation result;
    auto& m = result.module;
    m.functions.emplace_back("unused").ret(0);
    m.functions.emplace_back("entry").ret(0);
    m.entry = 1;
    m.globals = {2, Word(1) << 32, ~Word(0)};
    for (Index cell : {1, 2, 3}) {
        try {
            pruneFunctions(result, std::array<Index, 2>{0, cell});
            CHECK(false);
        } catch (const std::invalid_argument&) {
            CHECK(m.entry == 1 && m.globals[0] == 2 && m.functions.size() == 2);
        }
    }
}

void deepChain() {
    Compilation result;
    auto& m = result.module;
    constexpr Index count = 4096;
    for (Id i = 0; i < count; ++i) {
        m.functions.emplace_back("dead").ret(0);
        auto& live = m.functions.emplace_back("live");
        if (i) live.emit(0, {Kind::call, Type::unit, i * 2 - 1});
        live.ret(0);
    }
    m.entry = count * 2 - 1;
    pruneFunctions(result, {});
    CHECK(m.entry == count - 1 && m.functions.size() == count && result.initializer == none);
    vm::Machine vm(lower(m));
    CHECK(vm.execute());
}
} // namespace

int main() {
    closure();
    callbacks();
    virtualCalls();
    explicitCells();
    nullPointer();
    invalidRelocations();
    deepChain();
    std::cout << "Function reachability and relocation checks passed\n";
}
