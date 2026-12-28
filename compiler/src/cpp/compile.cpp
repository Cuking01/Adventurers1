#include "../closed.hpp"
#include "generator.hpp"

#include <algorithm>

namespace advcc::cpp {
namespace {
std::optional<Literal> staticValue(Unit& unit, const Variable& v, Ty context) {
    if (v.type->object() || v.type->reference() || !v.init) return std::nullopt;
    try {
        return castConstant(unit.types, v.name, evaluateConstant(unit, v.init, context, nullptr, v.type),
                            v.type);
    } catch (const Error&) {
        if (v.flags.constant) throw;
        return std::nullopt;
    }
}
} // namespace

void Generator::initializeGlobal(const Variable& global) {
    // Static values land in the image before any dynamic initialization runs.
    if (global.flags.constant && !global.type->reference()) return;
    auto index = tx.globals.at(global.name.text).address;
    if (global.flags.staticInit) return initializeStaticImage(index, global, global.type);
    if (staticArray(index, global.type, global.init, global.name))
        return;
    else if (auto value = staticValue(unit, global, staticContext)) {
        module().globals[index - 1] = value->bits;
        if (global.type->codePointer()) tx.materializeFunctions(index - 1, global.type, global.name);
    } else if (global.type->reference()) {
        auto source = staticReference(global.init, global.type, global.name);
        store(address(index, true), source);
    } else if (global.init || global.type->object())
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
    // A dependent signature can instantiate further templates while
    // looking up its return type. A nested synchronization must publish
    // those additions without jumping ahead to an outer declaration that
    // depends on the very signature we are computing.
    const bool nested = declaring;
    declaring = true;
    while (declared < unit.functions.size()) {
        const auto first = declared;
        declared = unit.functions.size();
        const auto end = declared;
        for (auto i = first; i < end; ++i)
            if (unit.functions[i].templateInstance) queuedInstances.insert(&unit.functions[i]);
        for (auto i = first; i < end; ++i) {
            auto& fn = unit.functions[i];
            if (!fn.templateInstance || queuedInstances.erase(&fn)) declare(fn);
        }
    }
    declaring = nested;
    if (nested) return;
    // Looking up a late class may re-enter here while deducing a global
    // initializer. Do not start later globals until that deduction returns.
    // Named dependencies can still request individual declarations.
    if (pending.empty()) allocate();
    if (layoutDone.size() != unit.layoutCount) dispatchTables();
}

Callable Translation::specialized(Function& fn, const Token& at) {
    // Constant evaluation may already have formed the instance, so it
    // can belong to a suspended batch rather than the most recent one.
    if (queuedInstances.erase(&fn)) declare(fn);
    auto entry = functions.find(fn.name.text);
    if (entry == functions.end() || entry->second.empty())
        fail(at, "recursive use before deduction of function signature");
    return entry->second.front();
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

void Translation::build(Object* object, std::span<const std::string> exports) {
    auto& m = result.module;
    objectMode = object != nullptr;
    m.systems = options.systems;
    synchronize();
    if (object) {
        m.entry = none; // init() is never the entry while building an object
        prepareImports(*object);
        // An exported constant may be the only use of a callback template.
        // Materialize these roots in the same order as a manifest export
        // set, before draining the work list. Keep the caller's order for
        // the list of public symbols returned by finishObject().
        std::vector<std::string> ordered(exports.begin(), exports.end());
        std::ranges::sort(ordered);
        for (const auto& name : ordered)
            if (auto it = globals.find(name); it != globals.end() && it->second.syntax->flags.constant)
                storage(it->second);
    } else {
        const auto entry =
            options.entry.empty() ? (functions.contains("decide") ? "decide" : "main") : options.entry;
        auto found = functions.find(entry);
        if (found == functions.end()) throw Error({"<entry>"}, "no entry function '" + entry + "'");
        const auto& choices = found->second;
        const auto& fn = *choices.front().syntax;
        if (choices.size() != 1 || !fn.body || choices.front().system || fn.flags.immediate)
            fail(fn.name, "entry must have a single definition");
        m.entry = require(choices.front()).id;
    }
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
            if (var.flags.external) continue;
            if (auto it = unit.staticMembers.find(var.name.text); it != unit.staticMembers.end())
                setup.staticContext = it->second.owner;
            const auto start = setup.block;
            const auto first = setup.f.blocks[start].code.size();
            setup.initializeGlobal(var);
            if (setup.block == start) setup.staticAddresses(var, first);
            setup.staticContext = nullptr;
        } else
            break;
    }
    setup.finishInitializer();
    if (object) return finishObject(*object, exports);
    result.functionCells = std::move(functionCells);
    ir::detail::optimizeProgram(result, options.optimization);
}
} // namespace advcc::cpp

namespace advcc {
namespace {
void parseSource(cpp::Unit& unit, Source source, const CompileOptions& options) {
    unit.options = &options;
    auto tokens = preprocess(std::move(source), options.include, options.limits, options.preamble);
    concatenateStrings(tokens);
    cpp::parse(unit, std::move(tokens));
}
} // namespace

Object compileObject(Source source, std::span<const std::string> exports, const CompileOptions& options) {
    cpp::Unit unit;
    parseSource(unit, std::move(source), options);
    cpp::Translation translation(unit, options);
    Object object;
    translation.build(&object, exports);
    return object;
}

Compilation compile(Source source, const CompileOptions& options) {
    cpp::Unit unit;
    parseSource(unit, std::move(source), options);
    cpp::Translation translation(unit, options);
    translation.build();
    return std::move(translation.result);
}
} // namespace advcc
