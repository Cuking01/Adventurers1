#include "emitter.hpp"

namespace advcc::ts {

// All first-class functions use (optional secondary result, environment,
// user arguments...). Keep the public/direct signature of a named function
// intact. Its canonical closure is an immutable one-cell global.
void namedClosure(Object& object, Function& fn) {
    auto& module = object.module;
    object.functionCells.push_back(Id(module.globals.size()));
    module.globals.push_back(module.functions.size() + 1);
    fn.callable = Id(module.globals.size());
    auto& wrapper = module.functions.emplace_back("$wrap." + fn.name.text, fn.result->abi);
    std::vector<Id> args;
    if (fn.result->pair()) args.push_back(wrapper.parameter(0, Cell::pointer));
    wrapper.parameter(0, Cell::pointer);
    for (auto& parameter : fn.params) {
        auto type = parameter.declared;
        args.push_back(wrapper.parameter(0, type->abi));
        if (type->pair()) args.push_back(wrapper.parameter(0, Cell::pointer));
    }
    auto value = wrapper.emit(0, {Kind::call, fn.result->abi, fn.id, std::move(args)});
    wrapper.ret(0, fn.result == &unit ? none : value);
}

std::pair<Id, Id> Layouts::closureDescriptor(const Function& fn) {
    // Copy immutable bindings directly into the environment. Managed
    // values and mutable boxes each contribute exactly one traced cell.
    Id width = 1;
    std::vector<Word> data{0, 0};
    for (auto binding : fn.captures) {
        if (binding->boxed() || binding->type->managed()) data.push_back(width);
        width += binding->captureWidth();
    }
    if (data.size() == 2) return {width, 0};
    data[0] = width;
    data[1] = data.size() - 2;
    auto& words = object.module.globals;
    auto [it, fresh] = descriptors.emplace(data, Id(words.size()) + 1);
    if (fresh) words.insert(words.end(), data.begin(), data.end());
    return {width, it->second};
}

Id Emitter::captureSlot(const Binding& b) {
    Id at = 1;
    for (auto capture : owner->captures) {
        if (capture == &b) return offset(environment, at);
        at += capture->captureWidth();
    }
    throw std::logic_error("missing lexical capture");
}

// A reassigned binding captured through multiple closures has one shared
// box. No address into the creating function's stack escapes.
Id Emitter::box(const Binding& b) {
    if (b.owner == owner) return read(slot(false, b.slot), Cell::pointer);
    return read(captureSlot(b), Cell::pointer);
}

void Emitter::replaceBox(const Binding& b, Value value) {
    auto mark = roots;
    if (value.type->managed()) protect(value.id);
    // A box uses the same scan layout as a one-element linear array.
    auto data = invoke(Service::allocate, {constant(b.type->width()), descriptor(b.type, true)});
    write(slot(false, b.slot), data);
    store(field(b.type, data), value);
    release(mark);
}

Value Emitter::makeClosure(const Expression& e) {
    auto& fn = *e.callee;
    if (!fn.lambda) return {e.type, slot(true, fn.callable)};
    auto [width, descriptor] = layouts.closureDescriptor(fn);
    auto p = invoke(Service::allocate,
                    {constant(width), descriptor ? slot(true, descriptor) : constant(0, Cell::pointer)});
    write(p, f.emit(block, {Kind::function, Cell::pointer, fn.id}));
    capture(fn, p);
    return {e.type, p};
}

void Emitter::capture(const Function& fn, Id p) {
    Id at = 1;
    for (auto b : fn.captures) {
        if (b->boxed()) {
            auto shared = box(*b);
            write(offset(p, at), shared);
        } else {
            auto value = load(binding(*b));
            write(offset(p, at), value.id);
            if (b->type->pair()) write(offset(p, at + 1), value.extra);
        }
        at += b->captureWidth();
    }
}

Emitter::Callback Emitter::callback(const E& e) {
    if (e->form != Form::closure) return {expr(e)};
    auto& fn = *e->callee;
    // A named function may be passed on as a value by its own body,
    // including through a nested escaping closure. Keep its identity.
    if (fn.self.binding) return {expr(e), &fn};
    if (!fn.lambda || fn.captures.empty()) return {{e->type, constant(0, Cell::pointer)}, &fn};
    // Immediate arrows never expose the environment's address. Every
    // captured reference stays rooted in the enclosing activation or
    // its own live environment. Nested escaping arrows copy values and
    // shared boxes, never a pointer into this stack-allocated record.
    auto p = slot(false, f.locals);
    ++f.locals; // Preserve the offset convention of ordinary environments.
    for (auto* b : fn.captures)
        f.locals += b->captureWidth();
    capture(fn, p);
    return {{e->type, p}, &fn};
}

Value Emitter::apply(Callback callback, std::vector<Value> args) {
    auto [closure, target] = callback;
    auto type = closure.type->element;
    std::vector<Id> inputs;
    if (!target) inputs.push_back(read(closure.id, Cell::pointer));
    Id second = none;
    if (type->pair()) {
        second = slot(false, f.locals++);
        inputs.push_back(second);
    }
    if (!target || target->lambda) inputs.push_back(closure.id);
    for (std::size_t i = 0; i < closure.type->parameters.size(); ++i) {
        auto value = adapt(args[i], closure.type->parameters[i]);
        inputs.push_back(value.id);
        if (value.type->pair()) inputs.push_back(value.extra);
    }
    auto result = f.emit(block, {target ? Kind::call : Kind::callIndirect, type->abi, target ? target->id : 0,
                                 std::move(inputs)});
    return {type, result, second == none ? none : read(second, Cell::pointer)};
}
} // namespace advcc::ts
