#include "bit_fields.hpp"
#include "generator.hpp"
#include <memory>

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
    if (global.flags.constant) return;
    auto index = tx.globals.at(global.name.text).address;
    if (!global.bindings.empty() && global.type->tag == Tag::Array) {
        auto source = eval(global.init);
        copy(address(index, true), global.type, source, global.name);
        return endExpression();
    }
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
    if (!f.blocks[0].code.empty() || f.blocks.size() != 1) {
        prologue();
        f.ret(block);
        if (hasPackedStores) PackedStores(f).run();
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
            queuedDeclarations.insert(&unit.functions[i]);
        for (auto i = first; i < end; ++i) {
            auto& fn = unit.functions[i];
            if (queuedDeclarations.erase(&fn)) declare(fn);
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

void Translation::publish(const std::string& key) {
    // A member's dependent return type may need another class whose
    // methods were discovered later in this same declaration batch.
    // Publish just that overload set, in source order. Nested declarations
    // can grow the deque, so retain indices rather than iterators.
    if (!declaring || queuedDeclarations.empty()) return;
    const auto end = declared;
    for (std::size_t i = 0; i < end; ++i) {
        auto& fn = unit.functions[i];
        if (fn.name.text == key && queuedDeclarations.erase(&fn)) declare(fn);
    }
}

std::vector<Callable>& Translation::overloads(const Token& name) {
    publish(name.text);
    auto entry = functions.find(name.text);
    if (entry == functions.end() || entry->second.empty())
        fail(name, "recursive use before deduction of function signature");
    return entry->second;
}

Callable Translation::specialized(Function& fn, const Token& at) {
    // Constant evaluation may already have formed the instance, so it
    // can belong to a suspended batch rather than the most recent one.
    if (queuedDeclarations.erase(&fn)) declare(fn);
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
    if (emitter.hasPackedStores) PackedStores(body).run();
    result.module.functions[target.id] = std::move(body);
    state = 2;
    --generationDepth;
}

void Translation::build(Object& object) {
    result.module.entry = none;
    synchronize();
    // An inline variable must keep its own initializer so the linker
    // can discard the other copies without changing declaration order.
    auto makeSetup = [&] { return std::make_unique<Generator>(*this, "$initialize", unit.types.unit); };
    auto setup = makeSetup();
    auto flush = [&](Index owner) {
        setup->finishInitializer();
        if (result.initializer != none) {
            object.initializers.push_back({result.initializer, owner});
            result.initializer = none;
        }
        setup = makeSetup();
    };
    // Instantiating a function or an initializer can add functions, assertions
    // and static members. Drain all three lists before terminating the setup
    // function. Never keep a reference into a growable work list across a call.
    std::size_t checked = 0, generated = 0, initialized = 0;
    for (;;) {
        synchronize();
        if (checked < unit.assertions.size())
            setup->emit(unit.assertions[checked++]);
        else if (generated < work.size())
            define(work[generated++]);
        else if (initialized < unit.globals.size()) {
            const auto& var = unit.globals[initialized++];
            if (var.flags.external) continue;
            const bool shared = sharedData(var);
            if (var.flags.constant && globals.at(var.name.text).declaredExtern)
                storage(globals.at(var.name.text));
            if (shared && !var.flags.constant) flush(0);
            if (auto it = unit.staticMembers.find(var.name.text); it != unit.staticMembers.end())
                setup->staticContext = it->second.owner;
            const auto start = setup->block;
            const auto first = setup->f.blocks[start].code.size();
            setup->initializeGlobal(var);
            if (setup->block == start) setup->staticAddresses(var, first);
            if (!var.bindings.empty()) setup->initializeBindings(var);
            setup->staticContext = nullptr;
            if (shared && !var.flags.constant) flush(globals.at(var.name.text).address);
        } else
            break;
    }
    flush(0);
    finishObject(object);
}
} // namespace advcc::cpp

namespace advcc {
namespace {
void parseSource(cpp::Unit& unit, Source source, const CompileOptions& options) {
    unit.options = &options;
    auto tokens = preprocess(std::move(source), options.include, options.limits, options.preamble);
    concatenateStrings(tokens);
    // Only SYS is intrinsic. Allocation functions use ordinary symbol resolution.
    cpp::parse(unit, preprocess({"<builtin>", R"cpp(
        unsigned __builtin_sys(unsigned, void*, unsigned);
        void* operator new(unsigned);
        void* operator new[](unsigned);
        void operator delete(void*);
        void operator delete[](void*);
    )cpp"}));
    cpp::parse(unit, std::move(tokens));
}
} // namespace

Object compileObject(Source source, const CompileOptions& options) {
    cpp::Unit unit;
    Object object;
    object.name = source.name;
    parseSource(unit, std::move(source), options);
    cpp::Translation translation(unit, options);
    translation.build(object);
    return object;
}

Compilation compile(Source source, const CompileOptions& options) {
    auto obj = compileObject(std::move(source), options);
    return link(std::span(&obj, 1), {options.entry, options.optimization});
}
} // namespace advcc
