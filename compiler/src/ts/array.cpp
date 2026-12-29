#include "emitter.hpp"

#include <bit>

namespace advcc::ts {

// JS array methods truncate finite fractional arguments toward zero. Clamp
// before conversion, retaining one sentinel at either end for at/lastIndexOf.
// VM array lengths fit in 32 bits even in the wide collector.
Id Emitter::position(Value value, Id length, Position mode) {
    auto x = convert(value, &number);
    auto nan = compute(Op::FTEST, Cell::mask, {x, constant(0x300)});
    x = compute(Op::SEL, Cell::f64, {nan, constant(0, Cell::f64), x});
    auto size = compute(Op::U2F, Cell::f64, {length});
    auto lower = compute(Op::FSUB, Cell::f64, {constant(std::bit_cast<Word>(-1.), Cell::f64), size});
    x = compute(Op::FMIN, Cell::f64, {size, x});
    x = compute(Op::FMAX, Cell::f64, {lower, x});
    auto index = compute(Op::F2I, Cell::i64, {x});
    if (mode == Position::count) return compute(Op::SMAX, Cell::u64, {index, constant(0)});
    auto negative = compute(Op::SLT, Cell::mask, {index, constant(0)});
    auto delta = compute(Op::SEL, Cell::u64, {negative, length, constant(0)});
    auto relative = compute(Op::ADD, Cell::u64, {index, delta});
    if (mode == Position::exact) return relative;
    if (mode == Position::through) {
        auto end = compute(Op::ADD, Cell::u64, {relative, constant(1)});
        return compute(Op::UMIN, Cell::u64, {end, length});
    }
    return compute(Op::SMAX, Cell::u64, {relative, constant(0)});
}

void Emitter::indices(Id count, const std::function<void(Id)>& body) {
    auto head = f.addBlock(), step = f.addBlock(), done = f.addBlock();
    auto i = f.parameter(head, Cell::u64);
    f.jump(block, head, {constant(0)});
    block = head;
    auto more = compute(Op::ULT, Cell::mask, {i, count});
    f.branch(block, more, {step}, {done});
    block = step;
    auto mark = roots;
    body(i);
    release(mark);
    auto next = compute(Op::ADD, Cell::u64, {i, constant(1)});
    f.jump(block, head, {next});
    block = done;
}

Value Emitter::arraySearch(Builtin op, Value array, Value needle, Id start, Id length) {
    bool back = op == Builtin::arrayLastIndexOf, includes = op == Builtin::arrayIncludes;
    auto type = definite(array.type->element);
    if (stringLike(type)) type = &stringType;
    bool maybeNan = type == &number ||
                    (type->tag == Tag::sum && std::ranges::find(type->arms, &number) != type->arms.end());
    auto head = f.addBlock(), examine = f.addBlock(), done = f.addBlock();
    auto cursor = f.parameter(head, Cell::u64);
    f.jump(block, head, {start});
    block = head;
    auto more = back ? compute(Op::NE, Cell::mask, {cursor, constant(0)})
                     : compute(Op::ULT, Cell::mask, {cursor, length});
    f.branch(block, more, {examine}, {done, {constant(~Word(0))}});
    block = examine;
    auto index = back ? compute(Op::SUB, Cell::u64, {cursor, constant(1)}) : cursor;
    auto item = arrayRead(array, index);
    auto match = binary("===", item, needle, type).id;
    if (includes && maybeNan) {
        auto a = binary("!==", item, item, type).id;
        auto b = binary("!==", needle, needle, type).id;
        auto both = compute(Op::AND, Cell::mask, {a, b});
        match = compute(Op::OR, Cell::mask, {match, both});
    }
    auto next = back ? index : compute(Op::ADD, Cell::u64, {index, constant(1)});
    f.branch(block, match, {done, {index}}, {head, {next}});
    block = done;
    auto found = f.parameter(done, Cell::u64);
    if (includes) return {&boolean, compute(Op::NE, Cell::mask, {found, constant(~Word(0))})};
    return {&number, compute(Op::I2F, Cell::f64, {found})};
}

void Emitter::append(Value dest, Value item) {
    auto mark = roots;
    if (item.type->managed()) protect(item.id);
    auto element = dest.type->element;
    auto p = invoke(Service::append, {dest.id, constant(element->width()), descriptor(element, true)});
    store(field(element, p), item);
    release(mark);
}

Id Emitter::sequenceSize(Value source, Id skip) {
    if (source.type->tag == Tag::tuple) {
        auto n = source.type->fields.size();
        return constant(n > skip ? n - skip : 0);
    }
    auto n = read(source.id, Cell::u64);
    if (!skip) return n;
    auto count = compute(Op::SUB, Cell::u64, {n, constant(skip)});
    return compute(Op::SMAX, Cell::u64, {count, constant(0)});
}

void Emitter::elements(Value source, Id skip, Id count, const std::function<void(Value, Id)>& body) {
    if (source.type->tag == Tag::tuple) {
        for (Id i = skip; i < source.type->fields.size(); ++i) {
            auto& member = source.type->fields[i];
            auto index = constant(i - skip);
            auto item = load(field(member.type, offset(source.id, member.offset)));
            body(item, index);
        }
    } else {
        indices(count, [&](Id i) {
            auto index = skip ? compute(Op::ADD, Cell::u64, {constant(skip), i}) : i;
            if (stringLike(source.type)) {
                auto at = compute(Op::U2F, Cell::f64, {index});
                body({&stringType, invoke(Service::slice, {source.id, at, at, constant(2)})}, i);
            } else
                body(arrayRead(source, index), i);
        });
    }
}

void Emitter::appendAll(Value dest, Value source) {
    // A flatMap callback may have just returned this handle. Keep it
    // visible while appending the elements triggers buffer allocations.
    auto mark = roots;
    protect(source.id);
    elements(source, 0, sequenceSize(source, 0), [&](Value item, Id) { append(dest, item); });
    release(mark);
}

Value Emitter::combine(Ty type, const std::vector<Piece>& pieces) {
    // All operands have now been evaluated and rooted. Neither measuring
    // nor copying these storage layouts can call back into user code.
    std::vector<Id> starts, counts;
    auto total = constant(0);
    for (auto& piece : pieces) {
        auto size = piece.expand ? sequenceSize(piece.source, piece.skip) : constant(1);
        starts.push_back(total);
        counts.push_back(size);
        total = compute(Op::ADD, Cell::u64, {total, size});
    }
    auto dest = allocateArray(type, total);
    protect(dest.id);
    auto data = read(offset(dest.id, 2), Cell::pointer);
    auto element = type->element;
    auto stride = constant(element->width());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        auto& piece = pieces[i];
        auto set = [&](Value item, Id relative) {
            auto index = compute(Op::ADD, Cell::u64, {starts[i], relative});
            auto address = compute(Op::IMAD, Cell::pointer, {index, stride, data});
            store(field(element, address), item);
        };
        if (piece.expand)
            elements(piece.source, piece.skip, counts[i], set);
        else
            set(piece.source, constant(0));
    }
    return dest;
}

Value Emitter::expand(const Expression& e) {
    if (e.args.back()->spread &&
        std::ranges::count_if(e.args, [](const E& arg) { return arg->spread; }) == 1) {
        std::vector<Piece> pieces;
        for (auto& arg : e.args)
            pieces.push_back({expr(arg), arg->spread, e.skip});
        return combine(e.type, pieces);
    }
    auto dest = allocateArray(e.type, constant(0));
    protect(dest.id);
    // Literal spread consumes its input *before* the next argument. This
    // differs from concat, whose arguments all precede the first copy.
    for (auto& arg : e.args) {
        auto mark = roots;
        auto item = expr(arg);
        if (arg->spread)
            appendAll(dest, item);
        else
            append(dest, item);
        release(mark);
    }
    return dest;
}

Value Emitter::arrayOperation(const Expression& e) {
    auto op = e.builtin;
    auto array = expr(e.args[0]->args[0]);
    auto element = array.type->element;
    // A later argument may mutate this same handle or trigger collection.
    // Keep each value rooted and fetch the length after the final argument.
    std::vector<Value> args;
    for (std::size_t i = 1; i < e.args.size(); ++i)
        args.push_back(expr(e.args[i]));
    auto length = read(array.id, Cell::u64);
    auto zero = constant(0);
    if (op == Builtin::arrayConcat) {
        std::vector<Piece> pieces{{array, true}};
        for (auto item : args)
            pieces.push_back({item, arrayLike(item.type)});
        return combine(e.type, pieces);
    }
    if (op == Builtin::arrayFlat) {
        auto dest = allocateArray(e.type, zero);
        protect(dest.id);
        indices(length, [&](Id i) { appendAll(dest, arrayRead(array, i)); });
        return dest;
    }
    auto one = constant(1);
    auto start = [&](std::size_t i, Id fallback, Position mode = Position::start) {
        if (i >= args.size()) return fallback;
        auto arg = args[i];
        if (!arg.type->missing) return position(arg, length, mode);
        // An explicit undefined normally uses the default. In splice it
        // removes zero items, and in lastIndexOf it starts at index zero.
        if (mode == Position::count) fallback = zero;
        if (mode == Position::through)
            fallback = compute(Op::UMIN, Cell::u64, {length, constant(1)});
        if (arg.type->tag == Tag::missing) return fallback;
        auto index = position(project(arg, &number, false), length, mode);
        return compute(Op::SEL, Cell::u64, {present(arg), index, fallback});
    };
    auto add = [&](Id a, Id b) { return compute(Op::ADD, Cell::u64, {a, b}); };
    auto sub = [&](Id a, Id b) { return compute(Op::SUB, Cell::u64, {a, b}); };
    auto span = [&](Id first, Id last) { return compute(Op::SMAX, Cell::u64, {zero, sub(last, first)}); };
    auto target = [&](Id i) { return Place{element, none, none, array.id, i}; };
    auto clear = [&](Id i) {
        auto p = resolve(target(i));
        write(p.address, constant(0, element->abi));
        if (element->pair()) write(p.extra, constant(0, Cell::pointer));
    };
    auto move = [&](Id from, Id to, Id count) {
        // In-place overlap is legal. Choose the traversal direction before
        // the first write, including when moving paired interface elements.
        auto backwards = compute(Op::ULT, Cell::mask, {from, to});
        indices(count, [&](Id i) {
            auto reverse = sub(sub(count, one), i);
            auto at = compute(Op::SEL, Cell::u64, {backwards, reverse, i});
            auto item = arrayRead(array, add(from, at));
            store(target(add(to, at)), item);
        });
    };
    if (op == Builtin::arrayIndexOf || op == Builtin::arrayIncludes || op == Builtin::arrayLastIndexOf) {
        auto needle = adapt(args.front(), element);
        auto first = op == Builtin::arrayLastIndexOf ? start(1, length, Position::through) : start(1, zero);
        return arraySearch(op, array, needle, first, length);
    }
    if (op == Builtin::arrayAt || op == Builtin::arrayShift) {
        auto index = op == Builtin::arrayShift ? zero : start(0, zero, Position::exact);
        auto valid = compute(Op::ULT, Cell::mask, {index, length});
        return choice(
            valid, e.type,
            [&] {
                auto item = arrayRead(array, index);
                if (op == Builtin::arrayShift) {
                    if (element->managed()) protect(item.id);
                    auto tail = sub(length, one);
                    move(one, zero, tail);
                    clear(tail);
                    write(array.id, tail);
                }
                return item;
            },
            [&] { return Value{&undefinedType, constant(0, Cell::pointer)}; });
    }
    if (op == Builtin::arrayToReversed) {
        auto result = allocateArray(e.type, length);
        protect(result.id);
        indices(length, [&](Id i) {
            auto item = arrayRead(array, sub(sub(length, one), i));
            store({element, none, none, result.id, i}, item);
        });
        return result;
    }
    if (op == Builtin::arrayReverse) {
        auto count = compute(Op::SHR, Cell::u64, {length, one});
        indices(count, [&](Id i) {
            auto j = sub(sub(length, one), i);
            auto a = arrayRead(array, i);
            auto b = arrayRead(array, j);
            store(target(i), b);
            store(target(j), a);
        });
        return array;
    }
    if (op == Builtin::arrayFill) {
        auto value = adapt(args.front(), element);
        auto first = start(1, zero);
        auto count = span(first, start(2, length));
        indices(count, [&](Id i) { store(target(add(first, i)), value); });
        return array;
    }
    if (op == Builtin::arrayCopyWithin) {
        auto dest = start(0, zero);
        auto source = start(1, zero);
        auto count = span(source, start(2, length));
        move(source, dest, compute(Op::UMIN, Cell::u64, {count, sub(length, dest)}));
        return array;
    }

    const bool unshift = op == Builtin::arrayUnshift;
    const bool replace = op == Builtin::arrayWith;
    const bool copying = replace || op == Builtin::arrayToSpliced;
    auto first = unshift ? zero : start(0, zero, replace ? Position::exact : Position::start);
    if (replace) guard(compute(Op::ULT, Cell::mask, {first, length}), 17);
    auto available = sub(length, first);
    Id remove = zero;
    if (replace) remove = one;
    else if (op == Builtin::arraySlice) remove = span(first, start(1, length));
    else if (!unshift)
        remove = compute(Op::UMIN, Cell::u64, {available, start(1, available, Position::count)});
    Value removed{&unit, none};
    if (!unshift && !copying) {
        removed = allocateArray(e.type, remove);
        protect(removed.id);
        indices(remove, [&](Id i) {
            auto item = arrayRead(array, add(first, i));
            store({element, none, none, removed.id, i}, item);
        });
        if (op == Builtin::arraySlice) return removed;
    }
    std::size_t begin = unshift ? 0 : replace ? 1 : std::min<std::size_t>(2, args.size());
    if (!e.packed)
        for (std::size_t i = begin; i < args.size(); ++i)
            args[i] = adapt(args[i], element);
    auto insert = e.packed ? read(args.back().id, Cell::u64) : constant(args.size() - begin);
    auto nextLength = add(sub(length, remove), insert);
    Value result = array;
    if (copying) {
        // A readonly receiver can be a view over a different element
        // stride. Copy only the retained elements through arrayRead.
        result = allocateArray(e.type, nextLength);
        protect(result.id);
    } else if (args.size() > begin) {
        indices(span(length, nextLength), [&](Id) {
            invoke(Service::append, {array.id, constant(element->width()), descriptor(element, true)});
        });
    }
    // These helpers append IR. Do not leave instruction order to the
    // host C++ compiler's choice of argument evaluation order.
    auto tail = sub(available, remove);
    auto destination = add(first, insert);
    auto source = add(first, remove);
    auto output = [&](Id i) { return Place{element, none, none, result.id, i}; };
    if (copying) {
        indices(first, [&](Id i) { store(output(i), arrayRead(array, i)); });
        indices(tail, [&](Id i) {
            auto item = arrayRead(array, add(source, i));
            store(output(add(destination, i)), item);
        });
    } else {
        move(source, destination, tail);
    }
    if (e.packed)
        indices(insert, [&](Id i) {
            auto item = arrayRead(args.back(), i);
            store(output(add(first, i)), item);
        });
    else
        for (std::size_t i = begin; i < args.size(); ++i)
            store(output(add(first, constant(i - begin))), args[i]);
    if (copying) return result;
    if (!unshift) {
        // Clear old references before shortening: the collector scans all
        // capacity to preserve references while an append is in progress.
        indices(span(nextLength, length), [&](Id i) { clear(add(nextLength, i)); });
        write(array.id, nextLength);
        return removed;
    }
    return {&number, compute(Op::U2F, Cell::f64, {nextLength})};
}
} // namespace advcc::ts
