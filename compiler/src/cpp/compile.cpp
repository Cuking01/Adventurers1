#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
std::optional<Literal> staticValue(Unit& unit, const Variable& v, Ty context) {
    if (v.type->object() || v.type->reference() || !v.init) return std::nullopt;
    try {
        return castConstant(unit.types, v.name, evaluateConstant(unit, v.init, context), v.type);
    } catch (const Error&) {
        if (v.flags.constant) throw;
        return std::nullopt;
    }
}
} // namespace

void Generator::initializeGlobal(const Variable& global) {
    // Static values land in the image before any dynamic initialization runs.
    auto index = tx.globals.at(global.name.text).address;
    if (auto entry = unit.constantObjects.find(global.name.text); entry != unit.constantObjects.end()) {
        const auto& cells = entry->second.cells;
        if (cells.size() != unit.cells(global.type, global.name.location))
            fail(global.name, "inconsistent constant object size");
        std::copy(cells.begin(), cells.end(), module().globals.begin() + (index - 1));
    } else if (staticArray(index, global.type, global.init, global.name))
        return;
    else if (auto value = staticValue(unit, global, staticContext))
        module().globals[index - 1] = value->bits;
    else if (global.type->reference())
        store(address(index, true), staticReference(global.init, global.type, global.name));
    else if (global.init || global.type->object())
        initialize(address(index, true), global.type, global.init, global.name);
    else if (global.type->readOnly)
        fail(global.name, "object requires an initializer");
    endExpression();
}

void Generator::finishInitializer() {
    if (auto it = tx.functions.find("init"); it != tx.functions.end() && f.name != "init") {
        auto& group = it->second;
        auto& user = group.front();
        if (group.size() != 1 || user.syntax->type != t.function(t.unit, {}) || user.system ||
            user.id == none)
            fail(user.syntax->name, "expected a single definition of void init()");
        if (user.id != module().entry)
            invoke(user.syntax->name, user.syntax->type, ir::Kind::call, user.id, {});
    }
    if (!f.blocks[0].code.empty() || f.blocks.size() != 1) {
        prologue();
        f.ret(block);
        tx.result.initializer = Id(module().functions.size());
        module().functions.push_back(std::move(f));
    }
}

void Translation::synchronize() {
    while (declared < unit.functions.size())
        declare(unit.functions[declared++]);
    allocate();
    if (layoutDone.size() != unit.records.size()) dispatchTables();
}

void Translation::define(Callable target) {
    auto& state = generation[target.id];
    if (state == 2) return;
    auto& syntax = *target.syntax;
    if (state == 1) fail(syntax.name, "recursive use before deduction of return type");
    if (++generationDepth > 64) fail(syntax.name, "excessive return type deduction depth");
    state = 1;
    Generator emitter(*this, syntax.name.text, syntax.type->sub);
    auto body = emitter.body(syntax);
    result.module.functions[target.id] = std::move(body);
    state = 2;
    --generationDepth;
}

void Translation::build() {
    auto& m = result.module;
    m.systems = options.systems;
    synchronize();
    const auto entry =
        options.entry.empty() ? (functions.contains("decide") ? "decide" : "main") : options.entry;
    auto found = functions.find(entry);
    if (found == functions.end()) throw Error({"<entry>"}, "no entry function '" + entry + "'");
    const auto& choices = found->second;
    const auto& fn = *choices.front().syntax;
    if (choices.size() != 1 || !fn.body || choices.front().system || fn.flags.immediate)
        fail(fn.name, "entry must have a single definition");
    m.entry = choices.front().id;
    Generator setup(*this, "$initialize", unit.types.unit);
    // Instantiating a function or an initializer can add functions, assertions
    // and static members. Drain all three lists before terminating the setup
    // function. Never keep a reference into a growable work list across a call.
    std::size_t checked = 0, generated = 0, initialized = 0;
    for (;;) {
        synchronize();
        if (checked < unit.assertions.size())
            setup.emit(unit.assertions[checked++]);
        else if (generated < work.size())
            define(work[generated++]);
        else if (initialized < unit.globals.size()) {
            const auto& var = unit.globals[initialized++];
            if (auto it = unit.staticMembers.find(var.name.text); it != unit.staticMembers.end())
                setup.staticContext = it->second.owner;
            setup.initializeGlobal(var);
            setup.staticContext = nullptr;
        } else
            break;
    }
    setup.finishInitializer();
    result.passes = ir::optimize(m, options.optimization);
    if (options.optimization > 1) pruneFunctions(result, functionCells);
}
} // namespace advcc::cpp

namespace advcc {
Compilation compile(Source source, const CompileOptions& options) {
    cpp::Unit unit;
    auto tokens = preprocess(std::move(source), options.include, options.limits, options.preamble);
    concatenateStrings(tokens);
    cpp::parse(unit, std::move(tokens));
    cpp::Translation translation(unit, options);
    translation.build();
    return std::move(translation.result);
}
} // namespace advcc
