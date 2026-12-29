#include "emitter.hpp"

#include <bit>

namespace advcc::ts {

Value Emitter::arrayFrom(const Expression& e) {
    auto source = expr(e.args[0]);
    bool map = e.args.size() >= 2;
    Callback mapper{{&unit, none}};
    if (map) mapper = callback(e.args[1]);
    // A mapped collection carries size, open, row projection and close
    // expressions after the public arguments. The output index need not
    // equal the row number because the input may have deleted entries.
    bool collection = e.args.size() == 6;
    bool sized = !collection && (source.type->tag == Tag::record || source.type->tag == Tag::shape);
    auto saved = placeholder;
    auto receiver = source;
    Id length;
    if (collection) {
        placeholder = receiver;
        length = index(completed(e.args[2]));
        source = expr(e.args[3]);
    } else if (sized) {
        auto& member = *source.type->find("length");
        auto count = load(field(member.type, fieldAddress(source, member)));
        length = position(count, constant(0xffffffff), Position::count);
    } else
        length = sequenceSize(source, 0);
    auto dest = allocateArray(e.type, length);
    if (!map) return dest;
    protect(dest.id);
    bool live = source.type->tag == Tag::array;
    auto put = [&](Value input, Id i) {
        auto mark = roots;
        if (input.type->managed()) protect(input.id);
        auto value = apply(mapper, {input, Value{&number, compute(Op::U2F, Cell::f64, {i})}});
        auto writeAt = [&] { store({e.type->element, none, none, dest.id, i}, value); };
        if (live) {
            auto fill = f.addBlock(), grow = f.addBlock(), join = f.addBlock();
            f.branch(block, compute(Op::ULT, Cell::mask, {i, length}), {fill}, {grow});
            block = fill;
            writeAt();
            jump(join);
            block = grow;
            append(dest, value);
            jump(join);
            block = join;
        } else
            writeAt();
        release(mark);
    };
    if (sized)
        indices(length, [&](Id i) { put({&undefinedType, constant(0, Cell::pointer)}, i); });
    else if (!live)
        elements(source, 0, length, put);
    else {
        // Array.from follows the iterator, including growth and shrinkage
        // during mapping. Ordinary map captures only the initial length.
        auto head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
        auto cursor = f.parameter(head, Cell::u64);
        auto used = collection ? f.parameter(head, Cell::u64) : cursor;
        auto advance = [&](Id next, Id count) {
            if (collection)
                f.jump(block, head, {next, count});
            else
                f.jump(block, head, {next});
        };
        auto zero = constant(0);
        advance(zero, zero);
        block = head;
        auto more = compute(Op::ULT, Cell::mask, {cursor, read(source.id, Cell::u64)});
        f.branch(block, more, {body}, {done});
        block = body;
        auto input = arrayRead(source, cursor);
        if (collection) {
            auto occupied = f.addBlock(), hole = f.addBlock();
            f.branch(block, present(input), {occupied}, {hole});
            block = hole;
            advance(compute(Op::ADD, Cell::u64, {cursor, constant(1)}), used);
            block = occupied;
            placeholder = project(input, definite(input.type), false);
            input = completed(e.args[4]);
        }
        put(input, used);
        auto next = compute(Op::ADD, Cell::u64, {cursor, constant(1)});
        advance(next, collection ? compute(Op::ADD, Cell::u64, {used, constant(1)}) : next);
        block = done;
        write(dest.id, used);
        if (collection) {
            placeholder = receiver;
            completed(e.args[5]);
            placeholder = saved;
        }
    }
    return dest;
}

// The iteration limit is captured before the first callback. Resolve the
// backing store anew for each element: user code can push and reallocate,
// replace elements or run the collector during the call.
Value Emitter::arrayMethod(const Expression& e) {
    auto operation = e.builtin;
    if (operation == Builtin::arrayFrom) return arrayFrom(e);
    auto receiver = expr(e.args[0]->args[0]);
    auto callee = callback(e.args[1]);
    Value initial{&unit, none};
    bool reduce = operation == Builtin::reduce || operation == Builtin::reduceRight;
    bool back = operation == Builtin::reduceRight || operation == Builtin::findLast ||
                operation == Builtin::findLastIndex;
    if (reduce && e.args.size() == 3) initial = expr(e.args[2]);
    auto length = read(receiver.id, Cell::u64);
    auto start = back ? length : constant(0);
    if (reduce && e.args.size() == 2) {
        guard(compute(Op::NE, Cell::mask, {length, constant(0)}), 21);
        if (back) start = compute(Op::SUB, Cell::u64, {length, constant(1)});
        initial = arrayRead(receiver, start);
        if (!back) start = constant(1);
    }
    bool map = operation == Builtin::map, filter = operation == Builtin::filter;
    bool flatten = operation == Builtin::flatMap;
    bool some = operation == Builtin::some, every = operation == Builtin::every;
    bool findIndex = operation == Builtin::findIndex || operation == Builtin::findLastIndex;
    bool find = operation == Builtin::find || operation == Builtin::findLast;
    Binding state{e.type, false, false};
    if (map || filter || flatten)
        initial = allocateArray(e.type, map ? length : constant(0));
    else if (some || every)
        initial = {&boolean, constant(every ? ~Word(0) : 0, Cell::mask)};
    else if (findIndex)
        initial = {&number, constant(std::bit_cast<Word>(-1.), Cell::f64)};
    else if (find)
        initial = {&undefinedType, constant(0, Cell::pointer)};
    if (e.type != &unit) bind(state, initial);

    auto head = f.addBlock(), body = f.addBlock(), done = f.addBlock();
    auto cursor = f.parameter(head, Cell::u64);
    f.jump(block, head, {start});
    block = head;
    auto remaining = compute(Op::UMIN, Cell::u64, {back ? cursor : length, read(receiver.id, Cell::u64)});
    auto more = back ? compute(Op::NE, Cell::mask, {remaining, constant(0)})
                     : compute(Op::ULT, Cell::mask, {cursor, remaining});
    f.branch(block, more, {body}, {done});
    block = body;
    auto i = back ? compute(Op::SUB, Cell::u64, {remaining, constant(1)}) : cursor;
    auto mark = roots;
    auto item = arrayRead(receiver, i);
    if (item.type->managed()) protect(item.id);
    std::vector<Value> inputs;
    if (reduce) inputs.push_back(load(binding(state)));
    auto index = compute(Op::U2F, Cell::f64, {i});
    inputs.insert(inputs.end(), {item, Value{&number, index}, receiver});
    auto value = apply(callee, std::move(inputs));
    if (map) {
        store({e.type->element, none, none, initial.id, i}, value);
    } else if (flatten) {
        appendAll(initial, value);
    } else if (reduce) {
        store(binding(state), value);
    } else if (filter) {
        auto keep = f.addBlock(), next = f.addBlock();
        auto test = truth(value);
        f.branch(block, test, {keep}, {next});
        block = keep;
        // The selected element may be unboxed or have a different width
        // and scan layout. Allocate using the result array's actual stride.
        auto ptr = invoke(Service::append,
                          {initial.id, constant(e.selected->width()), descriptor(e.selected, true)});
        auto selected = project(item, e.selected);
        store(field(e.selected, ptr), selected);
        jump(next);
        block = next;
    } else if (some || every || findIndex || find) {
        auto stop = f.addBlock(), next = f.addBlock();
        auto pass = truth(value);
        if (every) pass = compute(Op::NOT, Cell::mask, {pass});
        auto live = roots;
        f.branch(block, pass, {stop}, {next});
        block = stop;
        if (find) {
            auto selected = project(item, e.selected);
            store(binding(state), selected);
        } else if (findIndex)
            store(binding(state), {&number, index});
        else {
            auto outcome = constant(some ? ~Word(0) : 0, Cell::mask);
            store(binding(state), {&boolean, outcome});
        }
        release(mark);
        jump(done);
        block = next;
        roots = live;
    }
    release(mark);
    auto increment = back ? i : compute(Op::ADD, Cell::u64, {i, constant(1)});
    f.jump(block, head, {increment});
    block = done;
    if (map) write(initial.id, cursor);
    if (e.type == &unit) return {&unit, none};
    return load(binding(state));
}

} // namespace advcc::ts
