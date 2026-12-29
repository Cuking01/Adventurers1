#include "emitter.hpp"

#include <bit>

namespace advcc::ts {

// The iteration limit is captured before the first callback. Resolve the
// backing store anew for each element: user code can push and reallocate,
// replace elements or run the collector during the call.
Value Emitter::arrayMethod(const Expression& e) {
    auto operation = e.builtin;
    auto receiver = expr(e.args[0]->args[0]);
    auto callback = expr(e.args[1]);
    auto element = receiver.type->element;
    Value initial{&unit, none};
    if (operation == Builtin::reduce) initial = expr(e.args[2]);
    auto length = read(receiver.id, Cell::u64);
    bool map = operation == Builtin::map, filter = operation == Builtin::filter;
    bool some = operation == Builtin::some, every = operation == Builtin::every;
    bool findIndex = operation == Builtin::findIndex;
    bool find = operation == Builtin::find;
    Binding state{e.type, false, false};
    if (map || filter)
        initial = allocateArray(e.type, map ? length : constant(0));
    else if (some || every)
        initial = {&boolean, constant(every ? ~Word(0) : 0, Cell::mask)};
    else if (findIndex)
        initial = {&number, constant(std::bit_cast<Word>(-1.), Cell::f64)};
    else if (find)
        initial = {&undefinedType, constant(0, Cell::pointer)};
    if (e.type != &unit) bind(state, initial);

    auto head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    auto i = f.parameter(head, Cell::u64);
    f.jump(block, head, {constant(0)});
    block = head;
    auto remaining = compute(Op::UMIN, Cell::u64, {length, read(receiver.id, Cell::u64)});
    auto more = compute(Op::ULT, Cell::mask, {i, remaining});
    f.branch(block, more, {body}, {done});
    block = body;
    auto mark = roots;
    auto item = arrayRead(receiver, i);
    if (item.type->managed()) protect(item.id);
    std::vector<Value> inputs;
    if (operation == Builtin::reduce) inputs.push_back(load(binding(state)));
    auto index = compute(Op::U2F, Cell::f64, {i});
    inputs.insert(inputs.end(), {item, Value{&number, index}, receiver});
    auto value = indirect(callback, std::move(inputs));
    if (map) {
        store({e.type->element, none, none, initial.id, i}, value);
    } else if (operation == Builtin::reduce) {
        store(binding(state), value);
    } else if (filter) {
        auto keep = f.addBlock(), next = f.addBlock();
        auto test = truth(value);
        f.branch(block, test, {keep}, {next});
        block = keep;
        auto ptr =
            invoke(Service::append, {initial.id, constant(element->width()), descriptor(element, true)});
        store(field(element, ptr), item);
        jump(next);
        block = next;
    } else if (some || every || findIndex || find) {
        auto stop = f.addBlock(), next = f.addBlock();
        auto pass = truth(value);
        if (every) pass = compute(Op::NOT, Cell::mask, {pass});
        release(mark);
        f.branch(block, pass, {stop}, {next});
        block = stop;
        if (find)
            store(binding(state), item);
        else if (findIndex)
            store(binding(state), {&number, index});
        else
            store(binding(state), {&boolean, constant(some ? ~Word(0) : 0, Cell::mask)});
        jump(done);
        block = next;
    }
    release(mark);
    auto increment = compute(Op::ADD, Cell::u64, {i, constant(1)});
    f.jump(block, head, {increment});
    block = done;
    if (map) write(initial.id, i);
    if (e.type == &unit) return {&unit, none};
    return load(binding(state));
}

} // namespace advcc::ts
