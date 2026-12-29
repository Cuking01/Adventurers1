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

Id Layouts::closureDescriptor(Id captures) {
    if (!captures) return 0;
    std::vector<Word> data{captures + 1, captures};
    for (Id i = 1; i <= captures; ++i)
        data.push_back(i);
    auto& words = object.module.globals;
    auto [it, fresh] = descriptors.emplace(data, Id(words.size()) + 1);
    if (fresh) words.insert(words.end(), data.begin(), data.end());
    return it->second;
}

// A binding captured through multiple closures has just one box. Inner
// functions borrow its address from their own environment, never a stack
// offset in an outer frame. Globals are already stable and need no box.
Id Emitter::box(const Binding& b) {
    if (b.owner == owner) return read(slot(false, b.slot), Cell::pointer);
    auto& captures = owner->captures;
    auto it = std::ranges::find(captures, &b);
    if (it == captures.end()) throw std::logic_error("missing lexical capture");
    return read(offset(environment, Id(it - captures.begin()) + 1), Cell::pointer);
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
    auto descriptor = layouts.closureDescriptor(Id(fn.captures.size()));
    auto p = invoke(Service::allocate, {constant(fn.captures.size() + 1),
                                        descriptor ? slot(true, descriptor) : constant(0, Cell::pointer)});
    write(p, f.emit(block, {Kind::function, Cell::pointer, fn.id}));
    for (Id i = 0; i < fn.captures.size(); ++i)
        write(offset(p, i + 1), box(*fn.captures[i]));
    return {e.type, p};
}

Value Emitter::indirect(Value closure, std::vector<Value> args) {
    auto type = closure.type->element;
    std::vector<Id> inputs{read(closure.id, Cell::pointer)};
    Id second = none;
    if (type->pair()) {
        second = slot(false, f.locals++);
        inputs.push_back(second);
    }
    inputs.push_back(closure.id);
    for (std::size_t i = 0; i < closure.type->parameters.size(); ++i) {
        auto value = adapt(args[i], closure.type->parameters[i]);
        inputs.push_back(value.id);
        if (value.type->pair()) inputs.push_back(value.extra);
    }
    auto result = f.emit(block, {Kind::callIndirect, type->abi, 0, std::move(inputs)});
    return {type, result, second == none ? none : read(second, Cell::pointer)};
}
} // namespace advcc::ts
