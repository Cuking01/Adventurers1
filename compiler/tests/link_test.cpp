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
    placeholder(driver, "twice", Type::i64, "int(int)").parameter(0, Type::i64);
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
    table.symbols.push_back({"array", SymbolKind::data, 2, 2, "int[2]"});

    const std::array instances{
        LinkInstance{"team", &driver, {{"twice", {"library", "scale"}}, {"values", {"data", "array"}}}},
        LinkInstance{"library", &math}, LinkInstance{"data", &table}};
    for (unsigned level : {0u, 1u, 2u}) {
        auto compiled = advcc::link(instances, {"team", "start"}, level);
        const auto& m = compiled.module;
        CHECK(compiled.initializer == none);
        CHECK(m.functions[m.entry].name == "team::run");
        CHECK(compiled.functionCells == (std::vector<Index>{0, 3})); // removed imports, retained null
        CHECK(m.functions.at(m.globals[0] - 1).name == "library::scale");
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
        bad.back().object = &invalidTable;
        rejects("invalid pointer", [&] { advcc::link(bad, {"team", "start"}, (level + 1) % 3); });
        auto again = advcc::link(instances, {"team", "start"}, level);
        std::ostringstream firstImage, nextImage;
        writeImage(firstImage, buildImage(compiled, level != 0));
        writeImage(nextImage, buildImage(again, level != 0));
        CHECK(firstImage.str() == nextImage.str() && compiled.functionCells == again.functionCells);
    }
    CHECK(driver.module.globals[0] == 2 && driver.module.globals[3] == 3);
    CHECK(driver.module.entry == none && driver.module.functions[2].name == "run");
}

void copies() {
    Object counter, team, state;
    auto& step = counter.module.functions.emplace_back("step", Type::i64);
    counter.module.globals = {0, 0};
    counter.symbols = {{"calls", SymbolKind::data, 1, 1, "int", true},
                       {"tick", SymbolKind::function, 0, 0, "int()"},
                       {"step", SymbolKind::function, 0, 0, "int()"}};
    auto increment = [&](Index slot) {
        auto p = address(step, slot);
        auto next = step.compute(0, Op::ADD, Type::i64, {read(step, p), step.constant(0, 1)});
        step.emit(0, {Kind::store, Type::unit, 0, {p, next}});
        return next;
    };
    increment(1);
    step.ret(0, increment(2));
    state.module.globals = {0};
    state.symbols = {{"total", SymbolKind::data, 1, 1, "int"}};

    placeholder(team, "left", Type::i64, "int()");
    placeholder(team, "right", Type::i64, "int()");
    auto& run = team.module.functions.emplace_back("run", Type::i64);
    team.symbols.push_back({"run", SymbolKind::function, 2, 0, "int()"});
    run.emit(0, {Kind::call, Type::i64, 0});
    auto a = run.emit(0, {Kind::call, Type::i64, 0});
    auto b = run.emit(0, {Kind::call, Type::i64, 1});
    run.ret(0, run.compute(0, Op::IMAD, Type::i64, {a, run.constant(0, 100), b}));

    const std::array instances{
        LinkInstance{"a", &counter, {{"calls", {"common", "total"}}}},
        LinkInstance{"team", &team, {{"left", {"a", "step"}}, {"right", {"b", "tick"}}}},
        LinkInstance{"b", &counter, {{"calls", {"common", "total"}}}}, LinkInstance{"common", &state}};
    for (unsigned level : {0u, 1u, 2u}) {
        const auto compiled = advcc::link(instances, {"team", "run"}, level);
        CHECK(compiled.module.globals.size() == 3);
        vm::Machine machine(lower(compiled.module, level != 0));
        for (Word n = 1; n <= 8; ++n) {
            CHECK(machine.execute());
            CHECK(machine.entryFrame()[0] == n * 201);
            CHECK(machine.memory()[1] == n * 2 && machine.memory()[2] == n);
            CHECK(machine.memory()[3] == n * 3);
        }
    }
}

Object anchor() {
    Object obj;
    obj.module.functions.emplace_back("ready").ret(0);
    obj.symbols.push_back({"ready", SymbolKind::function, 0, 0, "void()"});
    return obj;
}

Object writer(Word digit) {
    auto obj = anchor();
    obj.module.globals = {0};
    obj.symbols.push_back({"log", SymbolKind::data, 1, 1, "int", true});
    obj.initializer = 1;
    auto& f = obj.module.functions.emplace_back("$initialize");
    Id p = address(f, 1);
    Id next = f.compute(0, Op::IMAD, Type::i64, {read(f, p), f.constant(0, 10), f.constant(0, digit)});
    f.emit(0, {Kind::store, Type::unit, 0, {p, next}});
    f.ret(0);
    return obj;
}

void initialization() {
    Object log;
    log.module.globals = {0};
    log.symbols.push_back({"value", SymbolKind::data, 1, 1, "int"});
    auto a = writer(1), b = writer(2), c = writer(3), d = writer(4);
    auto x = anchor(), y = anchor();
    for (Object* o : {&c, &d, &x, &y})
        placeholder(*o, "before", Type::unit, "void()");
    placeholder(y, "external", Type::unit, "void()");

    // c appears before b in the physical layout but depends on a, so b
    // initializes first. d inherits the dependency on c via the static x/y SCC.
    const LinkTarget value{"state", "value"};
    std::array instances{LinkInstance{"d", &d, {{"log", value}, {"before", {"x", "ready"}}}},
                         LinkInstance{"a", &a, {{"log", value}}},
                         LinkInstance{"c", &c, {{"log", value}, {"before", {"a", "ready"}}}},
                         LinkInstance{"b", &b, {{"log", value}}},
                         LinkInstance{"x", &x, {{"before", {"y", "ready"}}}},
                         LinkInstance{"y", &y, {{"before", {"x", "ready"}}, {"external", {"c", "ready"}}}},
                         LinkInstance{"state", &log}};
    auto compile = [&](unsigned level) { return advcc::link(instances, {"d", "ready"}, level); };
    for (unsigned level : {0u, 1u, 2u}) {
        auto image = buildImage(compile(level), level != 0);
        CHECK(image.initializer != none);
        vm::Machine machine(image.program);
        CHECK(machine.memory()[1] == 0);
        CHECK(machine.invoke(image.initializer, 100000));
        CHECK(machine.memory()[1] == 1234);
        CHECK(machine.execute());
        CHECK(machine.memory()[1] == 1234);
    }
    instances[2].bindings["before"] = {"d", "ready"};
    rejects("cycle", [&] { compile(0); });
    instances[2].bindings["before"] = {"c", "ready"};
    rejects("cycle", [&] { compile(2); });

    const std::array one{instances[1], instances[6]};
    auto single = advcc::link(one, {"a", "ready"});
    CHECK(single.initializer != none);
    CHECK(single.module.functions.at(single.initializer).name == "a::$initialize");
}

// Independently derive the expected order from the transitive closure.
// Small graphs permit a cubic oracle with no DFS or explicit SCCs.
void dependencyGraphs() {
    constexpr unsigned n = 8; // at most eight single-digit writes to log
    std::mt19937 rng(913739);
    for (int trial = 0; trial < 64; ++trial) {
        std::array<Object, n + 1> objects;
        std::array<std::array<bool, n + 1>, n + 1> reach{};
        std::vector<LinkInstance> plan;
        std::vector<unsigned> writers;
        for (unsigned i = 0; i < n; ++i) {
            const bool dynamic = rng() % 2;
            auto& obj = objects[i];
            obj = dynamic ? writer(i + 1) : anchor();
            auto& item = plan.emplace_back(LinkInstance{std::to_string(i), &obj});
            if (dynamic) {
                writers.push_back(i);
                item.bindings["log"] = {"state", "value"};
                reach[i][n] = true;
            }
            // Include forward DAGs as well as self-loops and larger cycles.
            for (unsigned j = 0; j < n; ++j) {
                if ((trial % 3 == 0 && i >= j) || rng() % 5) continue;
                auto name = "before" + std::to_string(j);
                placeholder(obj, name, Type::unit, "void()");
                item.bindings[name] = {std::to_string(j), "ready"};
                reach[i][j] = true;
            }
        }
        objects[n].module.globals = {0};
        objects[n].symbols = {{"value", SymbolKind::data, 1, 1, "int"}};
        plan.push_back({"state", &objects[n]});

        for (unsigned k = 0; k <= n; ++k)
            for (auto& row : reach)
                for (unsigned j = 0; j <= n; ++j)
                    if (row[k] && reach[k][j]) row[j] = true;
        const bool cycle = std::ranges::any_of(writers, [&](auto i) { return reach[i][i]; });
        std::array<unsigned, n + 1> depth{};
        for (unsigned pass = 0; pass < n; ++pass)
            for (unsigned i = 0; i <= n; ++i)
                for (unsigned j = 0; j <= n; ++j)
                    if (reach[i][j] && !reach[j][i]) depth[i] = std::max(depth[i], depth[j] + 1);
        Word expected = 0;
        for (unsigned d = 0; d <= n; ++d)
            for (auto i : writers)
                if (depth[i] == d) expected = 10 * expected + i + 1;

        for (unsigned level : {0u, 1u, 2u}) {
            auto build = [&] { return advcc::link(plan, {"0", "ready"}, level); };
            if (cycle) {
                rejects("cycle", build);
                continue;
            }
            auto image = buildImage(build(), level != 0);
            vm::Machine machine(image.program);
            CHECK((image.initializer == none) == writers.empty());
            if (image.initializer != none) CHECK(machine.invoke(image.initializer, 100000));
            CHECK(machine.execute() && machine.memory()[1] == expected);
        }
    }
}

// Validating or walking a long static cycle should not use the C++ call stack.
void cycle() {
    auto obj = anchor();
    placeholder(obj, "neighbor", Type::unit, "void()");
    obj.module.globals = {2}; // one callback to the imported neighbor per copy
    obj.functionCells = {0};
    std::vector<LinkInstance> instances;
    constexpr unsigned count = 4096;
    for (unsigned i = 0; i < count; ++i)
        instances.push_back(
            {std::to_string(i), &obj, {{"neighbor", {std::to_string((i + 1) % count), "ready"}}}});
    const auto result = advcc::link(instances, {"0", "ready"}, 0);
    CHECK(result.initializer == none && result.module.functions.size() == count);
    CHECK(result.functionCells.size() == count && result.module.globals.size() == count);
    for (unsigned i = 0; i < count; ++i)
        CHECK(result.module.globals[i] == 1 + (i + 1) % count);

    // Sharing verification never shares bindings or outlives a link call.
    auto& last = instances.back().bindings;
    last.clear();
    auto build = [&] { return advcc::link(instances, {"0", "ready"}, 0); };
    rejects("unresolved import", build);
    last["neighbor"] = {"0", "ready"};
    obj.module.functions.front().blocks.front().end = {};
    rejects("unterminated", build);
}

void systems() {
    Object caller, data;
    auto& f = caller.module.functions.emplace_back("run", Type::i64);
    auto value = f.constant(0, 17);
    f.ret(0, f.emit(0, {Kind::system, Type::i64, 0, {value}}));
    caller.symbols = {{"run", SymbolKind::function, 0, 0, "int()"}};
    caller.module.systems = {{"double", {Type::i64}, Type::i64, true}};
    const std::array instances{LinkInstance{"data", &data}, LinkInstance{"entry", &caller}};
    auto compile = [&] { return advcc::link(instances, {"entry", "run"}, 2); };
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

void invalidBindings() {
    Object consumer;
    placeholder(consumer, "call", Type::unit, "void()");
    consumer.module.globals = {0, 0};
    consumer.symbols.push_back({"array", SymbolKind::data, 1, 2, "int[2]", true});
    Object provider = anchor();
    provider.module.globals = {1, 2};
    provider.module.functions.emplace_back("private").ret(0);
    provider.symbols.push_back({"value", SymbolKind::data, 1, 2, "int[2]"});
    std::array instances{LinkInstance{"consumer", &consumer}, LinkInstance{"provider", &provider}};
    auto run = [&] { return advcc::link(instances, {"provider", "ready"}); };
    rejects("unresolved import", run);
    auto& names = instances[0].bindings;
    names["wrong"] = {"provider", "ready"};
    rejects("no import", run);
    names.clear();
    names["array"] = {"provider", "value"};
    auto& target = names["call"];
    target = {"unknown", "ready"};
    rejects("unknown instance", run);
    target = {"provider", "private"};
    rejects("no export", run);
    target = {"consumer", "call"};
    rejects("no export", run);
    target = {"provider", "value"};
    rejects("incompatible import", run);
    target = {"provider", "ready"};
    provider.symbols[1].cells = 1;
    rejects("incompatible import", run);
    provider.symbols[1].cells = 2;
    provider.symbols[0].type = "different ABI";
    rejects("incompatible import", run);
    provider.symbols[0].type = "void()";
    CHECK(run().module.globals == provider.module.globals);
    rejects("exported function", [&] { advcc::link(instances, {"provider", "value"}); });
    rejects("no export", [&] { advcc::link(instances, {"provider", "private"}); });
    rejects("no export", [&] { advcc::link(instances, {"consumer", "call"}); });
    rejects("optimization", [&] { advcc::link(instances, {"provider", "ready"}, 3); });
    provider.module.functions[0].parameter(0, Type::i64);
    rejects("signature", run);
    consumer.module.functions[0].parameter(0, Type::u64);
    rejects("signature", run);
    instances[1].name = "consumer";
    rejects("duplicate instance", run);
    instances[1] = {"provider", nullptr};
    rejects("missing object", run);
    rejects("missing instances", [] { advcc::link({}, {}); });
}

void invalidObjects() {
    auto broken = [](std::string_view expected, auto edit) {
        Object obj = anchor();
        obj.module.globals = {1, 1, 0};
        obj.symbols.push_back({"slot", SymbolKind::data, 3, 1, "int"});
        obj.functionCells = {0};
        obj.globalCells = {1};
        edit(obj);
        const std::array instances{LinkInstance{"test", &obj}};
        rejects(expected, [&] { advcc::link(instances, {"test", "ready"}); });
    };
    broken("duplicate symbol", [](Object& obj) { obj.symbols[1].name = "ready"; });
    broken("function import or export", [](Object& obj) { obj.symbols[0].typeFunctions = {"slot"}; });
    broken("function import or export", [](Object& obj) { obj.symbols[1].typeFunctions = {"missing"}; });
    broken("function symbol", [](Object& obj) { obj.symbols[0].cells = 1; });
    broken("function symbol", [](Object& obj) { obj.symbols[0].index = none; });
    broken("data symbol", [](Object& obj) { obj.symbols[1].index = 0; });
    broken("data symbol", [](Object& obj) { obj.symbols[1].cells = none; });
    broken("initializer", [](Object& obj) { obj.initializer = 42; });
    broken("initializer", [](Object& obj) {
        obj.initializer = 0;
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
    broken("cannot export",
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
    copies();
    initialization();
    dependencyGraphs();
    cycle();
    systems();
    invalidBindings();
    invalidObjects();
    std::cout << "IR module link checks passed\n";
}
