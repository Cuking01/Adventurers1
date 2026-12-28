#include "advcc/image.hpp"
#include "advcc/link.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>

using namespace advcc;
using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
template <class F> void rejects(std::string_view text, F operation) {
    try {
        operation();
    } catch (const std::invalid_argument& error) {
        if (std::string_view(error.what()).find(text) != std::string_view::npos) return;
        throw;
    }
    throw std::runtime_error("expected diagnostic: " + std::string(text));
}

Function& placeholder(Object& obj, std::string name, Type result, std::string type) {
    const auto index = Id(obj.module.functions.size());
    obj.symbols.push_back({name, SymbolKind::function, index, 0, std::move(type), true});
    auto& f = obj.module.functions.emplace_back(std::move(name), result);
    f.blocks[0].end = {End::trap, f.constant(0, 1)};
    return f;
}

Id address(Function& f, Index slot) {
    return f.emit(0, {Kind::global, Type::pointer, slot});
}

Id read(Function& f, Id pointer, Type type = Type::i64) {
    return f.emit(0, {Kind::load, type, 0, {pointer}});
}

void relocations() {
    Object driver, math, table;
    // Local slot 1 contains a function pointer. 2..3 are imported, 4 points
    // at the second imported cell and 9 points back to a private integer.
    // Slot 10 points just past the import. The numeric value 4 is also
    // the address of a private slot that will not move with the import.
    driver.module.globals = {2, 0, 0, 3, 3, 0, 2, 0, 5, 4};
    driver.pastEndCells = {9};
    driver.functionCells = {5, 0, 0};
    driver.globalCells = {3, 7, 8, 8};
    driver.module.functions.emplace_back("dead").ret(0);
    placeholder(driver, "scale", Type::i64, "int(int)").parameter(0, Type::i64);
    auto& f = driver.module.functions.emplace_back("run", Type::i64);
    auto first = read(f, address(f, 2));
    auto second = read(f, address(f, 3));
    auto dereferenced = read(f, read(f, address(f, 4), Type::pointer));
    auto direct = f.emit(0, {Kind::call, Type::i64, 1, {first}});
    auto pointer = f.emit(0, {Kind::function, Type::pointer, 1});
    auto indirect = f.emit(0, {Kind::callIndirect, Type::i64, 0, {pointer, second}});
    auto callback = read(f, address(f, 1), Type::pointer);
    auto stored = f.emit(0, {Kind::callIndirect, Type::i64, 0, {callback, dereferenced}});
    f.ret(0, f.compute(0, Op::IADD3, Type::i64, {direct, indirect, stored}));
    // Neither detached nodes nor unreachable code are relocation sites.
    f.nodes.push_back({Kind::global, Type::pointer, 0});
    f.emit(f.addBlock(), {Kind::call, Type::i64, ~Word(0)});
    driver.module.entry = none;
    driver.symbols.push_back({"values", SymbolKind::data, 2, 2, "int[2]", true});
    driver.symbols.push_back({"start", SymbolKind::function, 2, 0, "int()"});

    math.module.functions.emplace_back("dead").ret(0);
    auto& scale = math.module.functions.emplace_back("scale", Type::i64);
    auto x = scale.parameter(0, Type::i64);
    scale.ret(0, scale.compute(0, Op::ADD, Type::i64, {x, x}));
    math.symbols.push_back({"scale", SymbolKind::function, 1, 0, "int(int)"});
    table.module.globals = {99, 5, 7};
    table.symbols.push_back({"values", SymbolKind::data, 2, 2, "int[2]"});

    const std::array instances{driver, math, table};
    for (unsigned level : {0u, 1u, 2u}) {
        auto compiled = advcc::link(instances, {"start", level});
        const auto& m = compiled.module;
        CHECK(compiled.initializer == none);
        CHECK(m.functions[m.entry].name == "run");
        CHECK(compiled.functionCells == (std::vector<Index>{0, 3})); // removed imports, retained null
        CHECK(m.functions.at(m.globals[0] - 1).name == "scale");
        CHECK(m.globals == (std::vector<Word>{m.globals[0], 11, 3, 0, 2, 0, 3, 12, 99, 5, 7}));
        if (level < 2)
            CHECK(m.functions.size() == 4 && m.entry == 1 && m.globals[0] == 4);
        else
            CHECK(m.functions.size() == 2 && m.entry == 0 && m.globals[0] == 2);
        vm::Machine machine(lower(m, level != 0));
        CHECK(machine.execute());
        CHECK(machine.entryFrame()[0] == 38);

        // Fail in the last instance, after all of the driver's references
        // have already been patched. Reusing the original objects must
        // produce the same image, even after a failed link at another level.
        auto invalidTable = table;
        invalidTable.globalCells = {0}; // the integer 99 is not a pointer
        auto bad = instances;
        bad.back() = invalidTable;
        rejects("invalid pointer", [&] { advcc::link(bad, {"start", (level + 1) % 3}); });
        auto again = advcc::link(instances, {"start", level});
        std::ostringstream firstImage, nextImage;
        writeImage(firstImage, buildImage(compiled, level != 0));
        writeImage(nextImage, buildImage(again, level != 0));
        CHECK(firstImage.str() == nextImage.str() && compiled.functionCells == again.functionCells);
    }
    CHECK(driver.module.globals[0] == 2 && driver.module.globals[3] == 3);
    CHECK(driver.module.entry == none && driver.module.functions[2].name == "run");
}

Object anchor() {
    Object obj;
    obj.module.functions.emplace_back("ready").ret(0);
    obj.symbols.push_back({"ready", SymbolKind::function, 0, 0, "void()"});
    return obj;
}

void systems() {
    Object caller, data;
    auto& f = caller.module.functions.emplace_back("run", Type::i64);
    auto value = f.constant(0, 17);
    f.ret(0, f.emit(0, {Kind::system, Type::i64, 0, {value}}));
    caller.symbols = {{"run", SymbolKind::function, 0, 0, "int()"}};
    caller.module.systems = {{"double", {Type::i64}, Type::i64, true}};
    auto compile = [&] { return advcc::link(std::array{data, caller}, {"run", 2}); };
    rejects("SYS table", compile);
    data.module.systems = caller.module.systems;
    auto& sys = data.module.systems.front();
    sys.stable = false;
    rejects("SYS table", compile);
    sys = caller.module.systems.front();
    sys.name = "other";
    rejects("SYS table", compile);
    sys = caller.module.systems.front();
    sys.result = Type::mask;
    rejects("SYS table", compile);
    sys = caller.module.systems.front();
    sys.arguments = {Type::unit};
    rejects("invalid SYS argument", compile);
    sys = caller.module.systems.front();
    const auto linked = compile();
    CHECK(linked.module.systems.size() == 1 && linked.module.systems[0].stable);
    vm::SystemCall host{1, 1, 2, [](std::span<const Word> in, std::span<Word> out) {
                            out[0] = in[0] * 2;
                            return true;
                        }};
    vm::Machine machine(lower(linked.module), {}, {host});
    CHECK(machine.execute() && machine.entryFrame()[0] == 34);
}

void invalidObjects() {
    auto broken = [](std::string_view expected, auto edit) {
        Object obj = anchor();
        obj.module.globals = {1, 1, 0};
        obj.symbols.push_back({"slot", SymbolKind::data, 3, 1, "int"});
        obj.functionCells = {0};
        obj.globalCells = {1};
        edit(obj);
        const std::array instances{obj};
        rejects(expected, [&] { advcc::link(instances, {"ready"}); });
    };
    broken("duplicate symbol", [](Object& obj) { obj.symbols[1].name = "ready"; });
    broken("function symbol", [](Object& obj) { obj.symbols[0].cells = 1; });
    broken("function symbol", [](Object& obj) { obj.symbols[0].index = none; });
    broken("data symbol", [](Object& obj) { obj.symbols[1].index = 0; });
    broken("data symbol", [](Object& obj) { obj.symbols[1].cells = none; });
    broken("initializer", [](Object& obj) { obj.initializers.push_back({42}); });
    broken("initializer", [](Object& obj) {
        obj.initializers.push_back({0});
        obj.module.functions[0].parameter(0, Type::u64);
    });
    broken("function placeholder", [](Object& obj) { obj.symbols[0].imported = true; });
    broken("data placeholder", [](Object& obj) {
        obj.symbols[1].imported = true;
        obj.module.globals[2] = 7;
    });
    broken("data placeholder", [](Object& obj) {
        obj.symbols[1].imported = true;
        obj.symbols.push_back({"alias", SymbolKind::data, 3, 1, "int", true});
    });
    broken("data placeholder",
           [](Object& obj) { obj.symbols.push_back({"alias", SymbolKind::data, 3, 1, "int", true}); });
    broken("relocation", [](Object& obj) { obj.functionCells.push_back(1); });
    broken("relocation", [](Object& obj) { obj.globalCells.push_back(3); });
    broken("relocation", [](Object& obj) { obj.pastEndCells.push_back(1); });
    broken("invalid pointer", [](Object& obj) {
        obj.pastEndCells = {2};
        obj.module.globals[2] = 1;
    });
    broken("invalid pointer", [](Object& obj) {
        obj.pastEndCells = {2};
        obj.module.globals[2] = 5;
    });
    broken("relocation", [](Object& obj) {
        obj.symbols[1].imported = true;
        obj.globalCells.push_back(2);
    });
    broken("invalid pointer", [](Object& obj) { obj.module.globals[0] = Word(1) << 32; });
    broken("invalid pointer", [](Object& obj) { obj.module.globals[1] = ~Word(0); });
    broken("unterminated", [](Object& obj) { obj.module.functions.emplace_back("unexported"); });
}
} // namespace

int main() {
    relocations();
    systems();
    invalidObjects();
    std::cout << "IR module link checks passed\n";
}
