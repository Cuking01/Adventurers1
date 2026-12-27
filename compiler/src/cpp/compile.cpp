#include "generator.hpp"

namespace advcc::cpp {
namespace {
std::optional<Literal> staticValue(Unit& unit, const Variable& v) {
    if (v.type->object() || v.type->reference() || !v.init) return std::nullopt;
    try {
        return castConstant(unit.types, v.name, evaluateConstant(unit, v.init), v.type);
    } catch (const Error&) {
        if (v.flags.constant) throw;
        return std::nullopt;
    }
}
} // namespace

void Generator::initializeGlobals() {
    // All data cells have already been allocated. Static values are installed
    // before executing any dynamic initializer, regardless of source order.
    for (std::size_t i = 0; i < unit.globals.size(); ++i) {
        const auto& global = unit.globals[i];
        auto index = tx.globals.at(global.name.text).address;
        if (auto value = staticValue(unit, global))
            module().globals[index - 1] = value->bits;
        else if (global.init || global.type->object())
            initialize(address(index, true), global.type, global.init, global.name);
        else if (global.type->reference() || global.type->readOnly)
            fail(global.name, "object requires an initializer");
        endExpression();
    }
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
    for (auto s : unit.assertions)
        setup.emit(s);
    setup.initializeGlobals();
    // Parsing a specialization may introduce new functions. IDs remain stable,
    // but references into the module and the work list do not survive growth.
    for (std::size_t i = 0; i < work.size(); ++i)
        define(work[i]);
    result.passes = ir::optimize(m, options.optimization);
}
} // namespace advcc::cpp

namespace advcc {
Compilation compile(Source source, const CompileOptions& options) {
    cpp::Unit unit;
    auto tokens = preprocess(std::move(source), options.include, options.limits);
    concatenateStrings(tokens);
    cpp::parse(unit, std::move(tokens));
    cpp::Translation translation(unit, options);
    translation.build();
    return std::move(translation.result);
}
} // namespace advcc
